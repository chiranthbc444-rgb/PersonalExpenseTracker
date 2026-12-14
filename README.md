# Personal Expense Tracker 💳

A full-stack web application built with **C++** for the backend and **HTML/CSS/JavaScript** for the frontend.

## ✨ Features

- **Dashboard** — Monthly summary with interactive bar & doughnut charts
- **Expense Management** — Add, edit, delete, and search expenses
- **Category Tracking** — Food & Dining, Transport, Shopping, Entertainment, Education, Bills, Healthcare, and more
- **Monthly Budgets** — Set budgets per month and track remaining balance
- **Savings Goals** — Create savings goals with deadlines and progress bars
- **🔥 7-Day No-Spend Challenge** — Set a challenge to eliminate non-essential spending for 7 days, monitor daily clean streaks, and track projected savings!
- **Reports** — Visual category-wise spending breakdown (Chart.js)

## 🛠 Tech Stack

| Layer     | Technology |
|-----------|------------|
| Backend   | **C++17** with [cpp-httplib](https://github.com/yhirose/cpp-httplib) (header-only HTTP server) |
| Database  | **SQLite** (amalgamation compiled from source — zero install) |
| Frontend  | **HTML5 + CSS3 + JavaScript** |
| Charts    | **Chart.js** (via CDN) |

## 📁 Project Structure

```
PersonalExpenseTracker/
├── server.cpp              # C++ web server (all REST API routes)
├── httplib.h               # Header-only HTTP library
├── sqlite3.c / sqlite3.h   # SQLite amalgamation (compiled as C)
├── Makefile                 # Build configuration
├── expenses.db              # SQLite database (auto-created)
├── expense_tracker.cpp      # Original console-based tracker
├── templates/
│   ├── index.html           # Main web page
│   └── static/
│       ├── style.css        # Stylesheet
│       └── script.js        # Frontend JavaScript
└── README.md
```

## 🚀 Quick Start

### Prerequisites

- **MinGW g++** (GCC for Windows) — comes with MSYS2
- No other dependencies needed!

### Build & Run

```bash
# Compile SQLite as C, then build the server
gcc -O2 -c -o sqlite3.o sqlite3.c
g++ -std=c++17 -O2 -o server.exe server.cpp sqlite3.o -lws2_32

# Or use Make:
make

# Start the server
./server.exe
```

Then open **http://127.0.0.1:8080** in your browser.

### Using the Console App

The original console-based C++ tracker is also included:

```bash
g++ -std=c++17 -O2 -o personalexpensetracker.exe expense_tracker.cpp
./personalexpensetracker.exe
```

## 📡 REST API

| Method | Endpoint                | Description |
|--------|-------------------------|-------------|
| GET    | `/api/expenses`         | List all expenses |
| POST   | `/api/expenses`         | Add a new expense |
| PUT    | `/api/expenses/:id`     | Update an expense |
| DELETE | `/api/expenses/:id`     | Delete an expense |
| GET    | `/api/budgets`          | List all budgets |
| POST   | `/api/budgets`          | Set/update a monthly budget |
| GET    | `/api/goals`            | List savings goals |
| POST   | `/api/goals`            | Create a savings goal |
| PUT    | `/api/goals/:id`        | Update a savings goal |
| DELETE | `/api/goals/:id`        | Delete a savings goal |
| GET    | `/api/challenges`       | List no-spend challenges with 7-day breakdown |
| POST   | `/api/challenges`       | Start a new 7-day no-spend challenge |
| PUT    | `/api/challenges/:id`   | Update challenge status (completed/active) |
| DELETE | `/api/challenges/:id`   | Delete a challenge |
| GET    | `/api/dashboard?month=` | Dashboard summary for a month |

## 📸 Screenshots

Open `http://127.0.0.1:8080` after running `server.exe` to see:

- 📊 Dashboard with summary cards and charts
- ➕ Add expense form with category selection
- 📋 Searchable transaction history table
- 🎯 Monthly budget tracker
- 🐷 Savings goals with progress bars
