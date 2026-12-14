
from flask import Flask, render_template, request, jsonify
import sqlite3
from datetime import date, datetime
from pathlib import Path

app = Flask(__name__)

DB_PATH = Path(__file__).with_name("expenses.db")


# ---------- DATABASE ----------

def get_db():
    conn = sqlite3.connect(DB_PATH)
    conn.row_factory = sqlite3.Row
    return conn


def init_db():
    with get_db() as db:
        db.executescript("""
            CREATE TABLE IF NOT EXISTS expenses (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                date TEXT NOT NULL,
                category TEXT NOT NULL,
                description TEXT,
                amount REAL NOT NULL
            );

            CREATE TABLE IF NOT EXISTS budgets (
                month TEXT PRIMARY KEY,
                amount REAL NOT NULL
            );

            CREATE TABLE IF NOT EXISTS savings_goals (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                name TEXT NOT NULL,
                target REAL NOT NULL,
                saved REAL NOT NULL DEFAULT 0,
                deadline TEXT NOT NULL
            );
        """)


# ---------- HELPERS ----------

def valid_date(value):
    try:
        datetime.strptime(value, "%Y-%m-%d")
        return True
    except (ValueError, TypeError):
        return False


def error(message, status=400):
    return jsonify({"error": message}), status


# ---------- WEBSITE ----------

@app.route("/")
def home():
    return render_template("index.html")


# ---------- EXPENSES ----------

@app.route("/api/expenses", methods=["GET"])
def get_expenses():
    with get_db() as db:
        rows = db.execute(
            "SELECT * FROM expenses ORDER BY date DESC, id DESC"
        ).fetchall()
    return jsonify([dict(row) for row in rows])


@app.route("/api/expenses", methods=["POST"])
def add_expense():
    data = request.get_json(silent=True) or {}

    expense_date = data.get("date", "")
    category = str(data.get("category", "")).strip()
    description = str(data.get("description", "")).strip()

    try:
        amount = float(data.get("amount", 0))
    except (TypeError, ValueError):
        return error("Amount must be a number.")

    if not valid_date(expense_date):
        return error("Enter a valid date (YYYY-MM-DD).")
    if not category:
        return error("Category is required.")
    if amount <= 0:
        return error("Amount must be greater than zero.")

    with get_db() as db:
        cursor = db.execute("""
            INSERT INTO expenses (date, category, description, amount)
            VALUES (?, ?, ?, ?)
        """, (expense_date, category, description, amount))
        expense_id = cursor.lastrowid

    return jsonify({"message": "Expense added!", "id": expense_id}), 201


@app.route("/api/expenses/<int:expense_id>", methods=["PUT"])
def update_expense(expense_id):
    data = request.get_json(silent=True) or {}

    expense_date = data.get("date", "")
    category = str(data.get("category", "")).strip()
    description = str(data.get("description", "")).strip()

    try:
        amount = float(data.get("amount", 0))
    except (TypeError, ValueError):
        return error("Amount must be a number.")

    if not valid_date(expense_date) or not category or amount <= 0:
        return error("Please enter valid expense details.")

    with get_db() as db:
        cursor = db.execute("""
            UPDATE expenses
            SET date=?, category=?, description=?, amount=?
            WHERE id=?
        """, (expense_date, category, description, amount, expense_id))

    if cursor.rowcount == 0:
        return error("Expense not found.", 404)

    return jsonify({"message": "Expense updated!"})


@app.route("/api/expenses/<int:expense_id>", methods=["DELETE"])
def delete_expense(expense_id):
    with get_db() as db:
        cursor = db.execute(
            "DELETE FROM expenses WHERE id=?", (expense_id,)
        )

    if cursor.rowcount == 0:
        return error("Expense not found.", 404)

    return jsonify({"message": "Expense deleted!"})


# ---------- BUDGETS ----------

@app.route("/api/budgets", methods=["GET"])
def get_budgets():
    with get_db() as db:
        rows = db.execute("SELECT * FROM budgets ORDER BY month DESC").fetchall()
    return jsonify([dict(row) for row in rows])


@app.route("/api/budgets", methods=["POST"])
def set_budget():
    data = request.get_json(silent=True) or {}
    month = data.get("month", "")

    try:
        amount = float(data.get("amount", -1))
    except (TypeError, ValueError):
        return error("Budget must be a number.")

    try:
        datetime.strptime(month, "%Y-%m")
    except (ValueError, TypeError):
        return error("Month must use YYYY-MM format.")

    if amount < 0:
        return error("Budget cannot be negative.")

    with get_db() as db:
        db.execute("""
            INSERT INTO budgets (month, amount)
            VALUES (?, ?)
            ON CONFLICT(month) DO UPDATE SET amount=excluded.amount
        """, (month, amount))

    return jsonify({"message": "Budget saved!"})


# ---------- SAVINGS GOALS ----------

@app.route("/api/goals", methods=["GET"])
def get_goals():
    with get_db() as db:
        rows = db.execute(
            "SELECT * FROM savings_goals ORDER BY deadline"
        ).fetchall()

    goals = []
    for row in rows:
        goal = dict(row)
        goal["remaining"] = max(0, goal["target"] - goal["saved"])
        goal["progress"] = round(
            min(100, goal["saved"] / goal["target"] * 100), 1
        )
        goals.append(goal)

    return jsonify(goals)


@app.route("/api/goals", methods=["POST"])
def add_goal():
    data = request.get_json(silent=True) or {}
    name = str(data.get("name", "")).strip()
    deadline = data.get("deadline", "")

    try:
        target = float(data.get("target", 0))
        saved = float(data.get("saved", 0))
    except (TypeError, ValueError):
        return error("Goal amounts must be numbers.")

    if not name or not valid_date(deadline):
        return error("Enter a goal name and valid deadline.")
    if target <= 0 or saved < 0 or saved > target:
        return error("Check your target and saved amounts.")

    with get_db() as db:
        cursor = db.execute("""
            INSERT INTO savings_goals (name, target, saved, deadline)
            VALUES (?, ?, ?, ?)
        """, (name, target, saved, deadline))

    return jsonify({"message": "Savings goal created!",
                    "id": cursor.lastrowid}), 201


@app.route("/api/goals/<int:goal_id>", methods=["PUT"])
def update_goal(goal_id):
    data = request.get_json(silent=True) or {}
    name = str(data.get("name", "")).strip()
    deadline = data.get("deadline", "")

    try:
        target = float(data.get("target", 0))
        saved = float(data.get("saved", 0))
    except (TypeError, ValueError):
        return error("Goal amounts must be numbers.")

    if not name or not valid_date(deadline):
        return error("Enter a goal name and valid deadline.")
    if target <= 0 or saved < 0 or saved > target:
        return error("Check your target and saved amounts.")

    with get_db() as db:
        cursor = db.execute("""
            UPDATE savings_goals
            SET name=?, target=?, saved=?, deadline=?
            WHERE id=?
        """, (name, target, saved, deadline, goal_id))

    if cursor.rowcount == 0:
        return error("Goal not found.", 404)

    return jsonify({"message": "Goal updated!"})


@app.route("/api/goals/<int:goal_id>", methods=["DELETE"])
def delete_goal(goal_id):
    with get_db() as db:
        cursor = db.execute(
            "DELETE FROM savings_goals WHERE id=?", (goal_id,)
        )

    if cursor.rowcount == 0:
        return error("Goal not found.", 404)

    return jsonify({"message": "Goal deleted!"})


# ---------- DASHBOARD SUMMARY ----------

@app.route("/api/dashboard")
def dashboard():
    month = request.args.get("month", date.today().strftime("%Y-%m"))

    with get_db() as db:
        total = db.execute("""
            SELECT COALESCE(SUM(amount), 0)
            FROM expenses WHERE date LIKE ?
        """, (month + "%",)).fetchone()[0]

        categories = db.execute("""
            SELECT category, SUM(amount) AS total
            FROM expenses WHERE date LIKE ?
            GROUP BY category ORDER BY total DESC
        """, (month + "%",)).fetchall()

        budget_row = db.execute(
            "SELECT amount FROM budgets WHERE month=?", (month,)
        ).fetchone()

        goal_count = db.execute("""
            SELECT COUNT(*) FROM savings_goals
            WHERE saved < target
        """).fetchone()[0]

    budget = budget_row["amount"] if budget_row else 0

    return jsonify({
        "month": month,
        "total_expenses": round(total, 2),
        "budget": budget,
        "remaining": round(budget - total, 2),
        "budget_used_percent": round(total / budget * 100, 1)
            if budget > 0 else 0,
        "categories": [dict(row) for row in categories],
        "active_goals": goal_count
    })


# ---------- START ----------

if __name__ == "__main__":
    init_db()
    print("Personal Expense Tracker Web App")
    print("Open http://127.0.0.1:5000 in your browser")
    app.run(debug=True)
