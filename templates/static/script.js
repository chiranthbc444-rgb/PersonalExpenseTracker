
const API = "/api";

let expenses = [];
let goals = [];
let challenges = [];
let categoryChart = null;
let expenseChart = null;

const currency = new Intl.NumberFormat("en-IN", {
    style: "currency",
    currency: "INR",
    maximumFractionDigits: 2
});

const $ = (id) => document.getElementById(id);

function money(value) {
    return currency.format(Number(value) || 0);
}

function escapeHTML(value) {
    return String(value ?? "").replace(/[&<>"']/g, (char) => ({
        "&": "&amp;",
        "<": "&lt;",
        ">": "&gt;",
        '"': "&quot;",
        "'": "&#39;"
    })[char]);
}

async function api(url, options = {}) {
    const response = await fetch(API + url, {
        ...options,
        headers: {
            "Content-Type": "application/json",
            ...(options.headers || {})
        }
    });

    if (!response.ok) {
        const data = await response.json().catch(() => ({}));
        throw new Error(data.error || "Something went wrong. Please try again.");
    }

    return response.json();
}

function showMessage(id, message, success = true) {
    const element = $(id);
    if (!element) return;

    element.textContent = message;
    element.style.color = success ? "#16a34a" : "#dc2626";
}

function getMonth() {
    return $("selectedMonth")?.value ||
        new Date().toISOString().slice(0, 7);
}

/* DASHBOARD */

async function loadDashboard() {
    try {
        const data = await api(`/dashboard?month=${getMonth()}`);

        $("totalExpenses").textContent = money(data.total_expenses);
        $("monthlyBudget").textContent = money(data.budget);
        $("remainingBudget").textContent = money(data.remaining);
        $("budgetUsage").textContent =
            `${Number(data.budget_used_percent || 0).toFixed(1)}% used`;

        $("activeGoals").textContent = data.active_goals || 0;

        if ($("activeChallengeSummary")) {
            $("activeChallengeSummary").textContent = data.challenge_title || "None";
        }
        if ($("challengeProgressSummary")) {
            $("challengeProgressSummary").textContent = data.challenge_subtitle || "Avoid non-essentials";
        }

        renderCharts(data);
    } catch (error) {
        console.error(error);
    }
}

/* EXPENSES */

async function loadExpenses() {
    try {
        expenses = await api("/expenses");
        renderExpenses();
    } catch (error) {
        console.error(error);
    }
}

function renderExpenses() {
    const table = $("expenseTable");
    if (!table) return;

    const search = $("searchExpenses")?.value.toLowerCase() || "";

    const filtered = expenses.filter(expense =>
        `${expense.category} ${expense.description} ${expense.date}`
            .toLowerCase()
            .includes(search)
    );

    if (!filtered.length) {
        table.innerHTML = `
            <tr><td colspan="5">No expenses found.</td></tr>
        `;
        return;
    }

    table.innerHTML = filtered.map(expense => `
        <tr>
            <td>${escapeHTML(expense.date)}</td>
            <td>${escapeHTML(expense.category)}</td>
            <td>${escapeHTML(expense.description || "-")}</td>
            <td>${money(expense.amount)}</td>
            <td>
                <button class="edit-btn" data-edit="${expense.id}">Edit</button>
                <button class="delete-btn" data-delete="${expense.id}">Delete</button>
            </td>
        </tr>
    `).join("");
}

$("expenseForm")?.addEventListener("submit", async event => {
    event.preventDefault();

    const expense = {
        date: $("expenseDate").value,
        category: $("expenseCategory").value,
        amount: Number($("expenseAmount").value),
        description: $("expenseDescription").value
    };

    try {
        await api("/expenses", {
            method: "POST",
            body: JSON.stringify(expense)
        });

        showMessage("expenseMessage", "Expense added successfully!");
        $("expenseForm").reset();
        $("expenseDate").value = new Date().toISOString().slice(0, 10);

        await loadExpenses();
        await loadChallenges();
        await loadDashboard();
    } catch (error) {
        showMessage("expenseMessage", error.message, false);
    }
});

$("searchExpenses")?.addEventListener("input", renderExpenses);

$("expenseTable")?.addEventListener("click", async event => {
    const editId = event.target.dataset.edit;
    const deleteId = event.target.dataset.delete;

    if (editId) {
        const expense = expenses.find(item => String(item.id) === editId);
        if (!expense) return;

        const amount = prompt("Enter new amount:", expense.amount);
        if (amount === null) return;

        const category = prompt("Enter category:", expense.category);
        if (category === null) return;

        const description = prompt("Enter description:", expense.description || "");
        if (description === null) return;

        const date = prompt("Enter date (YYYY-MM-DD):", expense.date);
        if (date === null) return;

        try {
            await api(`/expenses/${editId}`, {
                method: "PUT",
                body: JSON.stringify({
                    amount: Number(amount),
                    category,
                    description,
                    date
                })
            });

            await loadExpenses();
            await loadChallenges();
            await loadDashboard();
        } catch (error) {
            alert(error.message);
        }
    }

    if (deleteId && confirm("Delete this expense?")) {
        try {
            await api(`/expenses/${deleteId}`, {
                method: "DELETE"
            });

            await loadExpenses();
            await loadChallenges();
            await loadDashboard();
        } catch (error) {
            alert(error.message);
        }
    }
});

/* MONTHLY BUDGET */

$("budgetForm")?.addEventListener("submit", async event => {
    event.preventDefault();

    try {
        await api("/budgets", {
            method: "POST",
            body: JSON.stringify({
                month: getMonth(),
                amount: Number($("budgetAmount").value)
            })
        });

        showMessage("budgetMessage", "Budget saved successfully!");
        await loadDashboard();
    } catch (error) {
        showMessage("budgetMessage", error.message, false);
    }
});

/* SAVINGS GOALS */

async function loadGoals() {
    try {
        goals = await api("/goals");
        renderGoals();
        await loadDashboard();
    } catch (error) {
        console.error(error);
    }
}

function renderGoals() {
    const container = $("goalsList");
    if (!container) return;

    if (!goals.length) {
        container.innerHTML = "<p>No savings goals yet.</p>";
        return;
    }

    container.innerHTML = goals.map(goal => {
        const target = Number(goal.target) || 0;
        const saved = Number(goal.saved) || 0;
        const progress = target > 0
            ? Math.min((saved / target) * 100, 100)
            : 0;

        return `
            <div class="goal-card">
                <h3>${escapeHTML(goal.name)}</h3>
                <p>Saved: ${money(saved)}</p>
                <p>Target: ${money(target)}</p>
                <p>Remaining: ${money(Math.max(target - saved, 0))}</p>
                <div class="progress-track">
                    <div class="progress-fill" style="width:${progress}%"></div>
                </div>
                <p>${progress.toFixed(1)}% completed</p>
                <p>Deadline: ${escapeHTML(goal.deadline || "Not set")}</p>
                <button class="edit-btn" data-goal-edit="${goal.id}">Edit</button>
                <button class="delete-btn" data-goal-delete="${goal.id}">Delete</button>
            </div>
        `;
    }).join("");
}

$("goalForm")?.addEventListener("submit", async event => {
    event.preventDefault();

    try {
        await api("/goals", {
            method: "POST",
            body: JSON.stringify({
                name: $("goalName").value,
                target: Number($("goalTarget").value),
                saved: Number($("goalSaved").value || 0),
                deadline: $("goalDeadline").value
            })
        });

        showMessage("goalMessage", "Savings goal added!");
        $("goalForm").reset();

        await loadGoals();
    } catch (error) {
        showMessage("goalMessage", error.message, false);
    }
});

$("goalsList")?.addEventListener("click", async event => {
    const editId = event.target.dataset.goalEdit;
    const deleteId = event.target.dataset.goalDelete;

    if (editId) {
        const goal = goals.find(item => String(item.id) === editId);
        if (!goal) return;

        const name = prompt("Goal name:", goal.name);
        if (name === null) return;

        const target = prompt("Target amount:", goal.target);
        if (target === null) return;

        const saved = prompt("Saved amount:", goal.saved);
        if (saved === null) return;

        const deadline = prompt("Deadline (YYYY-MM-DD):", goal.deadline || "");
        if (deadline === null) return;

        try {
            await api(`/goals/${editId}`, {
                method: "PUT",
                body: JSON.stringify({
                    name,
                    target: Number(target),
                    saved: Number(saved),
                    deadline
                })
            });

            await loadGoals();
        } catch (error) {
            alert(error.message);
        }
    }

    if (deleteId && confirm("Delete this savings goal?")) {
        try {
            await api(`/goals/${deleteId}`, {
                method: "DELETE"
            });

            await loadGoals();
        } catch (error) {
            alert(error.message);
        }
    }
});

/* NO-SPEND CHALLENGES */

function formatDateLabel(dateStr) {
    if (!dateStr || dateStr.length < 10) return dateStr || "";
    const parts = dateStr.split("-");
    const d = new Date(parts[0], parts[1] - 1, parts[2]);
    return d.toLocaleDateString("en-US", { month: "short", day: "numeric" });
}

async function loadChallenges() {
    try {
        challenges = await api("/challenges");
        renderChallenges();
        await loadDashboard();
    } catch (error) {
        console.error(error);
    }
}

function renderChallenges() {
    const container = $("challengesList");
    if (!container) return;

    if (!challenges.length) {
        container.innerHTML = `
            <div class="empty-challenge-state">
                <span class="empty-icon">🔥</span>
                <h3>No Active Challenges</h3>
                <p>Start a 7-day challenge above to avoid non-essential spending, track your clean streak, and watch your savings grow!</p>
            </div>
        `;
        return;
    }

    const todayStr = new Date().toISOString().slice(0, 10);

    container.innerHTML = challenges.map(c => {
        const isCompleted = c.status === "completed";
        const isFailed = c.status === "failed";
        const isActive = c.status === "active";

        let badgeClass = "badge-active";
        let badgeText = `🟢 Active • Day ${c.days_passed} of ${c.duration_days}`;
        if (isCompleted) {
            badgeClass = "badge-completed";
            badgeText = "🏆 Completed";
        } else if (isFailed) {
            badgeClass = "badge-failed";
            badgeText = "❌ Forfeited";
        } else if (c.days_passed >= c.duration_days) {
            badgeClass = "badge-completed";
            badgeText = "🎉 Finished (7/7 Days)";
        }

        // Motivation message
        let motivationHtml = "";
        if (c.notes) {
            motivationHtml = `<div class="challenge-notes-box">💡 Rules: ${escapeHTML(c.notes)}</div>`;
        }

        let feedbackBanner = "";
        if (c.failed_days === 0 && c.days_passed > 0) {
            feedbackBanner = `
                <div class="challenge-motivation-banner success">
                    <span>🔥</span>
                    <div>
                        <strong>Incredible discipline!</strong> You have kept a 100% clean record with ₹0 non-essential spending over ${c.clean_days} day(s). You've already safeguarded ${money(c.savings_achieved)}!
                    </div>
                </div>
            `;
        } else if (c.failed_days > 0) {
            feedbackBanner = `
                <div class="challenge-motivation-banner warning">
                    <span>⚡</span>
                    <div>
                        <strong>Stay motivated!</strong> You've spent ${money(c.non_essential_spent)} on non-essentials so far. Don't let a bump stop you—protect your remaining ${money(c.savings_achieved)} of projected savings!
                    </div>
                </div>
            `;
        } else {
            feedbackBanner = `
                <div class="challenge-motivation-banner success">
                    <span>🎯</span>
                    <div>
                        <strong>Challenge Ready!</strong> Only essential expenses (bills, groceries, healthcare) allowed. You can save up to ${money(c.target_savings)} in ${c.duration_days} days!
                    </div>
                </div>
            `;
        }

        // Day ribbon
        const daysHtml = (c.days || []).map(d => {
            const isToday = d.date === todayStr;
            const dateLabel = formatDateLabel(d.date);
            let pillClass = "upcoming";
            let pillText = "⏳ Upcoming";

            if (d.status === "clean") {
                pillClass = "clean";
                pillText = "✅ Clean";
            } else if (d.status === "spent") {
                pillClass = "spent";
                pillText = `❌ ${money(d.spent)}`;
            }

            return `
                <div class="day-box ${isToday ? 'is-today' : ''}">
                    <span class="day-num">Day ${d.day}</span>
                    <span class="day-date">${dateLabel}${isToday ? ' (Today)' : ''}</span>
                    <span class="day-pill ${pillClass}">${pillText}</span>
                </div>
            `;
        }).join("");

        return `
            <div class="challenge-card">
                <div class="challenge-card-header">
                    <div class="challenge-title-group">
                        <h3>🔥 ${escapeHTML(c.name)}</h3>
                        <p class="challenge-dates">
                            📅 ${formatDateLabel(c.start_date)} – ${formatDateLabel(c.end_date)} (${c.duration_days} Days) • Restricted: <em>${escapeHTML(c.non_essential_categories)}</em>
                        </p>
                    </div>
                    <span class="badge-status ${badgeClass}">${badgeText}</span>
                </div>

                ${motivationHtml}

                <div class="challenge-stats-grid">
                    <div class="challenge-stat-box">
                        <span>Target Savings</span>
                        <strong>${money(c.target_savings)}</strong>
                    </div>
                    <div class="challenge-stat-box">
                        <span>Non-Essential Spent</span>
                        <strong style="color: ${c.non_essential_spent > 0 ? '#b91c1c' : '#15803d'}">
                            ${money(c.non_essential_spent)}
                        </strong>
                    </div>
                    <div class="challenge-stat-box highlight">
                        <span>Savings Protected</span>
                        <strong>${money(c.savings_achieved)}</strong>
                    </div>
                    <div class="challenge-stat-box">
                        <span>Clean Days</span>
                        <strong>${c.clean_days} / ${c.duration_days}</strong>
                    </div>
                </div>

                <div>
                    <div class="challenge-ribbon-title">
                        <span>Daily Progress Tracker</span>
                        <span>${c.clean_days} of ${c.duration_days} Days Clean (${c.progress_percent}%)</span>
                    </div>
                    <div class="challenge-progress-track">
                        <div class="challenge-progress-fill" style="width: ${c.progress_percent}%"></div>
                    </div>
                </div>

                <div class="challenge-days-ribbon">
                    ${daysHtml}
                </div>

                ${feedbackBanner}

                <div class="challenge-actions">
                    ${isActive ? `<button class="action-btn complete-btn" data-challenge-complete="${c.id}">✅ Mark as Completed</button>` : ''}
                    <button class="action-btn delete-btn" data-challenge-delete="${c.id}">🗑️ Delete</button>
                </div>
            </div>
        `;
    }).join("");
}

$("challengeForm")?.addEventListener("submit", async event => {
    event.preventDefault();

    const challenge = {
        name: $("challengeName").value.trim(),
        start_date: $("challengeStartDate").value,
        duration_days: Number($("challengeDuration").value) || 7,
        target_savings: Number($("challengeTarget").value) || 0,
        non_essential_categories: $("challengeCategories").value.trim(),
        notes: $("challengeNotes").value.trim()
    };

    try {
        await api("/challenges", {
            method: "POST",
            body: JSON.stringify(challenge)
        });

        showMessage("challengeMessage", "7-Day No-Spend Challenge started! 🔥");
        $("challengeNotes").value = "";

        await loadChallenges();
        await loadDashboard();
    } catch (error) {
        showMessage("challengeMessage", error.message, false);
    }
});

$("challengesList")?.addEventListener("click", async event => {
    const completeId = event.target.dataset.challengeComplete;
    const deleteId = event.target.dataset.challengeDelete;

    if (completeId) {
        try {
            await api(`/challenges/${completeId}`, {
                method: "PUT",
                body: JSON.stringify({ status: "completed" })
            });

            await loadChallenges();
            await loadDashboard();
        } catch (error) {
            alert(error.message);
        }
    }

    if (deleteId && confirm("Are you sure you want to delete this challenge?")) {
        try {
            await api(`/challenges/${deleteId}`, {
                method: "DELETE"
            });

            await loadChallenges();
            await loadDashboard();
        } catch (error) {
            alert(error.message);
        }
    }
});

/* CHARTS */

function renderCharts(data) {
    if (typeof Chart === "undefined") return;

    const categories = data.category_totals || {};
    const labels = Object.keys(categories);
    const values = Object.values(categories);

    if ($("categoryChart")) {
        if (categoryChart) categoryChart.destroy();

        categoryChart = new Chart($("categoryChart"), {
            type: "bar",
            data: {
                labels,
                datasets: [{
                    label: "Expenses",
                    data: values,
                    backgroundColor: "#3b82f6",
                    borderRadius: 6
                }]
            },
            options: {
                responsive: true,
                maintainAspectRatio: false,
                plugins: {
                    legend: { display: false }
                }
            }
        });
    }

    if ($("expenseChart")) {
        if (expenseChart) expenseChart.destroy();

        expenseChart = new Chart($("expenseChart"), {
            type: "doughnut",
            data: {
                labels,
                datasets: [{
                    data: values,
                    backgroundColor: [
                        "#3b82f6", "#10b981", "#f59e0b",
                        "#ef4444", "#8b5cf6", "#06b6d4",
                        "#ec4899", "#84cc16"
                    ]
                }]
            },
            options: {
                responsive: true,
                maintainAspectRatio: false
            }
        });
    }
}

/* MONTH SELECTOR */

$("selectedMonth")?.addEventListener("change", loadDashboard);

/* INITIALIZE */

document.addEventListener("DOMContentLoaded", async () => {
    const today = new Date().toISOString().slice(0, 10);
    $("expenseDate").value = today;
    if ($("challengeStartDate")) $("challengeStartDate").value = today;
    $("selectedMonth").value = new Date().toISOString().slice(0, 7);

    await loadExpenses();
    await loadGoals();
    await loadChallenges();
    await loadDashboard();
});
