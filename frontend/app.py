from flask import Flask, render_template, request, jsonify
import socket
import json
import os
import random

app = Flask(__name__)

TCP_IP = '127.0.0.1'
TCP_PORT = 8080

def send_to_server(message):
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        # Timeout to avoid hanging the web interface
        s.settimeout(2.0)
        s.connect((TCP_IP, TCP_PORT))
        s.sendall(message.encode('utf-8'))
        response = s.recv(8192).decode('utf-8')
        s.close()
        return response
    except Exception as e:
        return f"ERROR: {str(e)}"

# Fixed prep times mapping for simulation.
PIZZA_PREP_TIMES = {
    "Margherita": 4,
    "Pepperoni": 6,
    "Hawaiian": 7,
    "Veggie": 5,
    "Meat Lovers": 9,
    "Cheese": 3
}

@app.route('/')
def customer():
    return render_template('customer.html', is_gold=False)

@app.route('/gold')
def gold_customer():
    # Share the same template but pass the gold flag
    return render_template('customer.html', is_gold=True)

@app.route('/submit_order', methods=['POST'])
def submit_order():
    data = request.json
    username = data.get('username', 'Anonymous')
    pizza_type = data.get('pizza_type', 'Margherita')
    is_gold = data.get('is_gold', 0)
    
    # Clean inputs
    username = username.replace('|', '')
    pizza_type = pizza_type.replace('|', '')
    if not username: username = "Anonymous"
    
    prep_time = PIZZA_PREP_TIMES.get(pizza_type, random.randint(3, 8))
    
    # Protocol: SUBMIT|username|pizza_type|is_gold|prep_time
    msg = f"SUBMIT|{username}|{pizza_type}|{int(is_gold)}|{prep_time}"
    response = send_to_server(msg)
    
    if "OK" in response:
        return jsonify({"success": True, "message": "Chef received your order!"})
    else:
        return jsonify({"success": False, "message": f"Server error: {response}"}), 500

@app.route('/admin')
def admin():
    return render_template('admin.html')

@app.route('/api/status')
def get_status():
    response = send_to_server("STATUS")
    try:
        # Expected C response: {"chefs":[...], "queue":[...]}
        data = json.loads(response)
        
        # Pull history from the shared backend file
        history_path = os.path.join(os.path.dirname(__file__), '..', 'backend', 'history.log')
        history_lines = []
        if os.path.exists(history_path):
            with open(history_path, 'r') as f:
                history_lines = f.readlines()
        
        # Send back the last 50 entries Reversed
        data['history'] = [line.strip() for line in reversed(history_lines[-50:]) if line.strip()]
        return jsonify(data)
    except Exception as e:
        return jsonify({"error": str(e), "raw": response}), 500

@app.route('/api/clear_logs', methods=['POST'])
def clear_logs():
    try:
        history_path = os.path.join(os.path.dirname(__file__), '..', 'backend', 'history.log')
        if os.path.exists(history_path):
            with open(history_path, 'w') as f:
                f.write("")
        return jsonify({"success": True})
    except Exception as e:
        return jsonify({"error": str(e)}), 500

if __name__ == '__main__':
    app.run(debug=True, port=5000)
