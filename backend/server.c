#ifdef _WIN32
    #define _WIN32_WINNT 0x0600
    #include <winsock2.h>
    #include <windows.h>
    #include <process.h>
    #pragma comment(lib, "ws2_32.lib")

    // Simple pthread wrappers for Windows
    #define pthread_t HANDLE
    #define pthread_mutex_t CRITICAL_SECTION
    #define pthread_cond_t CONDITION_VARIABLE

    #define pthread_mutex_init(m, a) InitializeCriticalSection(m)
    #define pthread_mutex_lock(m) EnterCriticalSection(m)
    #define pthread_mutex_unlock(m) LeaveCriticalSection(m)
    #define pthread_mutex_destroy(m) DeleteCriticalSection(m)

    #define pthread_cond_init(c, a) InitializeConditionVariable(c)
    #define pthread_cond_wait(c, m) SleepConditionVariableCS(c, m, INFINITE)
    #define pthread_cond_signal(c) WakeConditionVariable(c)

    #define pthread_create(t, a, f, arg) (*(t) = (HANDLE)_beginthreadex(NULL, 0, (unsigned (__stdcall *)(void *))(f), (arg), 0, NULL))
    #define pthread_detach(t) CloseHandle(t)
#else
    #include <sys/socket.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #include <pthread.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_ORDERS 1000
#define NUM_CHEFS 3
#define PORT 8080

typedef struct {
    int id;
    char username[50];
    char pizza_type[50];
    int is_gold;
    int prep_time; // in seconds
    time_t arrival_time;
} Order;

Order queue[MAX_ORDERS];
int queue_count = 0;
int total_orders = 0;

pthread_mutex_t queue_mutex;
pthread_cond_t queue_cond;

typedef struct {
    int chef_id;
    int is_busy;
    Order current_order;
} Chef;

Chef chefs[NUM_CHEFS];

// Function to find the index of the next order to process
// Scheduling Logic:
// 1. Priority: Gold orders jump to the front.
// 2. SSTF: Shortest Seek (Prep) Time First.
// 3. FIFS: First-In-First-Serve for ties.
int get_next_order_index() {
    if (queue_count == 0) return -1;
    
    int best_index = -1;
    int has_gold = 0;

    // 1. Check for Gold (Priority queueing)
    for (int i = 0; i < queue_count; i++) {
        if (queue[i].is_gold) {
            return i; // Return the first Gold order we encounter (FIFS for Gold)
        }
    }
    
    // 2. SSTF logic (if no gold)
    int min_prep = 999999;
    for (int i = 0; i < queue_count; i++) {
        if (queue[i].prep_time < min_prep) {
            min_prep = queue[i].prep_time;
            best_index = i;
        }
    }
    // If there is a tie, min_prep logic naturally skips updating to the latter index,
    // thereby keeping the index of the one that arrived first (FIFS tie-breaker).
    
    return best_index;
}

void* chef_thread(void* arg) {
    int id = *((int*)arg);
    free(arg); // Free allocated memory for integer arg

    printf("Chef %d is ready to bake!\n", id);
    fflush(stdout);

    while (1) {
        pthread_mutex_lock(&queue_mutex);
        
        while (queue_count == 0) {
            pthread_cond_wait(&queue_cond, &queue_mutex);
        }
        
        int idx = get_next_order_index();
        Order order = queue[idx];
        
        // Remove from queue
        for (int i = idx; i < queue_count - 1; i++) {
            queue[i] = queue[i+1];
        }
        queue_count--;
        
        chefs[id].is_busy = 1;
        chefs[id].current_order = order;
        
        pthread_mutex_unlock(&queue_mutex);
        
        printf("Chef %d started order %d (%s) for %s [Prep: %ds]\n", 
            id, order.id, order.pizza_type, order.username, order.prep_time);
        fflush(stdout);
            
        // Simulate cooking using SSTF mapping
#ifdef _WIN32
        Sleep(order.prep_time * 1000); // ms
#else
        sleep(order.prep_time); // sec
#endif
        
        // Done cooking
        chefs[id].is_busy = 0;
        printf("Chef %d finished order %d!\n", id, order.id);
        fflush(stdout);
        
        // History Logger
        pthread_mutex_lock(&queue_mutex);
        FILE* fp = fopen("history.log", "a");
        if (fp) {
            time_t now = time(NULL);
            char* t = ctime(&now);
            t[strlen(t)-1] = '\0'; // Remove newline
            
            char* method = order.is_gold ? "Priority (Gold)" : "SSTF/FIFS";
            fprintf(fp, "[%s] Order %d | User: %s | Pizza: %s | Chef: %d | Time: %ds | Method: %s\n", 
                    t, order.id, order.username, order.pizza_type, id, order.prep_time, method);
            fclose(fp);
        }
        pthread_mutex_unlock(&queue_mutex);
    }
    return NULL;
}

void process_request(int client_socket, char* buffer) {
    // Protocol example: 
    // SUBMIT|user1|Margherita|1|5
    // STATUS

    char response[8192] = {0};

    if (strncmp(buffer, "SUBMIT|", 7) == 0) {
        char username[50] = {0};
        char pizza[50] = {0};
        int is_gold = 0, prep_time = 0;

        // Parse format: SUBMIT|username|pizza_type|is_gold|prep_time
        sscanf(buffer + 7, "%49[^|]|%49[^|]|%d|%d", username, pizza, &is_gold, &prep_time);

        pthread_mutex_lock(&queue_mutex);
        if (queue_count < MAX_ORDERS) {
            total_orders++;
            Order new_order;
            new_order.id = total_orders;
            strcpy(new_order.username, username);
            strcpy(new_order.pizza_type, pizza);
            new_order.is_gold = is_gold;
            new_order.prep_time = prep_time;
            new_order.arrival_time = time(NULL);

            queue[queue_count] = new_order;
            queue_count++;
            
            // Notify chefs
            pthread_cond_signal(&queue_cond);
            strcpy(response, "OK\n");
            printf("Received Order %d from %s (%s, gold=%d)\n", new_order.id, username, pizza, is_gold);
            fflush(stdout);
        } else {
            strcpy(response, "ERR_FULL\n");
        }
        pthread_mutex_unlock(&queue_mutex);
    } 
    else if (strncmp(buffer, "STATUS", 6) == 0) {
        pthread_mutex_lock(&queue_mutex);
        
        // Build JSON manually
        char json[8192] = {0};
        sprintf(json, "{\"chefs\":[");
        for (int i = 0; i < NUM_CHEFS; i++) {
            char chef_str[256];
            if (chefs[i].is_busy) {
                sprintf(chef_str, "{\"id\":%d,\"busy\":1,\"pizza\":\"%s\",\"user\":\"%s\"}", 
                        i, chefs[i].current_order.pizza_type, chefs[i].current_order.username);
            } else {
                sprintf(chef_str, "{\"id\":%d,\"busy\":0}", i);
            }
            strcat(json, chef_str);
            if (i < NUM_CHEFS - 1) strcat(json, ",");
        }
        
        strcat(json, "],\"queue\":[");
        for (int i = 0; i < queue_count; i++) {
            char order_str[256];
            sprintf(order_str, "{\"id\":%d,\"user\":\"%s\",\"pizza\":\"%s\",\"gold\":%d,\"prep\":%d}", 
                    queue[i].id, queue[i].username, queue[i].pizza_type, queue[i].is_gold, queue[i].prep_time);
            strcat(json, order_str);
            if (i < queue_count - 1) strcat(json, ",");
        }
        strcat(json, "]}");
        
        pthread_mutex_unlock(&queue_mutex);
        
        strcpy(response, json);
        strcat(response, "\n");
    } 
    else {
        strcpy(response, "INVALID_COMMAND\n");
    }

#ifdef _WIN32
    send(client_socket, response, strlen(response), 0);
#else
    write(client_socket, response, strlen(response));
#endif
}

void* client_thread(void* arg) {
    int client_socket = *((int*)arg);
    free(arg);

    char buffer[1024] = {0};
#ifdef _WIN32
    int valread = recv(client_socket, buffer, sizeof(buffer)-1, 0);
#else
    int valread = read(client_socket, buffer, sizeof(buffer)-1);
#endif
    
    if (valread > 0) {
        buffer[valread] = '\0';
        process_request(client_socket, buffer);
    }
    
#ifdef _WIN32
    closesocket(client_socket);
#else
    close(client_socket);
#endif
    return NULL;
}

int main() {
    pthread_mutex_init(&queue_mutex, NULL);
    pthread_cond_init(&queue_cond, NULL);
    // Initialize chefs
    for (int i = 0; i < NUM_CHEFS; i++) {
        chefs[i].chef_id = i;
        chefs[i].is_busy = 0;
        
        int* arg = malloc(sizeof(int));
        *arg = i;
        
        pthread_t tid;
        pthread_create(&tid, NULL, chef_thread, arg);
        pthread_detach(tid);
    }

    // Clear history on startup
    FILE* fp = fopen("./backend/history.log", "w");
    if (fp) fclose(fp);

#ifdef _WIN32
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        printf("WSAStartup failed.\n");
        return 1;
    }
#endif

    int server_fd;
    struct sockaddr_in address;
    int opt = 1;
    
#ifdef _WIN32
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == INVALID_SOCKET) {
        fprintf(stderr, "socket failed with error: %d\n", WSAGetLastError());
        exit(EXIT_FAILURE);
    }
#else
    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
        perror("socket failed");
        exit(EXIT_FAILURE);
    }
#endif
    
#ifndef _WIN32
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt))) {
        perror("setsockopt");
        exit(EXIT_FAILURE);
    }
#endif

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(PORT);

#ifdef _WIN32
    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) == SOCKET_ERROR) {
        fprintf(stderr, "bind failed with error: %d\n", WSAGetLastError());
        closesocket(server_fd);
        WSACleanup();
        exit(EXIT_FAILURE);
    }
#else
    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind failed");
        exit(EXIT_FAILURE);
    }
#endif
    
#ifdef _WIN32
    if (listen(server_fd, 50) == SOCKET_ERROR) {
        fprintf(stderr, "listen failed with error: %d\n", WSAGetLastError());
        closesocket(server_fd);
        WSACleanup();
        exit(EXIT_FAILURE);
    }
#else
    if (listen(server_fd, 50) < 0) {
        perror("listen");
        exit(EXIT_FAILURE);
    }
#endif
    
    printf("Multi-threaded Pizza Server Listening on port %d...\n", PORT);
    fflush(stdout);
    
    while (1) {
        int addrlen = sizeof(address);
        int client_socket;
        
#ifdef _WIN32
        client_socket = accept(server_fd, (struct sockaddr *)&address, &addrlen);
        if (client_socket == INVALID_SOCKET) {
#else
        client_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen);
        if (client_socket < 0) {
#endif
            perror("accept");
            continue;
        }
        
        int* arg = malloc(sizeof(int));
        *arg = client_socket;
        
        pthread_t c_tid;
        pthread_create(&c_tid, NULL, client_thread, arg);
        pthread_detach(c_tid);
    }
    
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
