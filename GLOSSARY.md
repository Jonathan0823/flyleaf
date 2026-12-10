# Flyleaf

Flyleaf is personal firmware for the reTerminal Sticky: a CrossPoint e-reader first, with small offline tools for focus and daily life around it.

## Records

**Record**:
One saved piece of the owner's data (a Task, a Habit, a session, an expense) with a stable identity that never changes, even across restarts, edits and later sync.
_Avoid_: entry, item, row

## Tasks

**Task**:
One personal thing to do, with a title and an optional due date; it is either open or done. Project work stays in Jira, not here.
_Avoid_: to-do, todo, item

**Today**:
The open Tasks due today or earlier, plus any Task the owner has pinned for today.
_Avoid_: agenda, daily list

**Pinned**:
A Task the owner has put on Today by hand, whatever its due date.

**Repeat rule**:
A schedule on a Task (every N days, chosen weekdays, or a date each month) that makes it a recurring Task: ticking it moves its due date to the next occurrence instead of marking it done. The latest tick can be undone the same Day, which puts the due date and pin back. Unlike a Habit, a recurring Task goes overdue when missed and keeps no streak.
_Avoid_: recurrence, schedule (for the rule)

## Habits

**Habit**:
Something the owner wants to do every day; each day it is either done or not. No weekly targets or streaks.
_Avoid_: routine, goal

**Tick**:
The Record that a Habit was done on a given day, made by the owner or automatically by a Linked Habit. Undoing an automatic Tick holds for the rest of that day.
_Avoid_: check-in, completion

**Linked Habit**:
A Habit ticked automatically once the day's Reading Sessions reach N minutes, the day's Focus Sessions reach N sessions, or (threshold fixed at 1) the first Expense saved on a Day. Undoing an automatic Tick holds for the rest of that Day; deleting that Day's Expense doesn't remove the Tick.
_Avoid_: auto habit, smart habit

## Days

**Day**:
The span from one local midnight to the next, in the device's time zone; Today, due dates and Ticks all use it.
_Avoid_: date (for the span)

## Expenses

**Expense**:
Money the owner spent: an amount in whole rupiah, a Category, an optional note and a Day. Recorded by hand now; from Phase 3 the phone can add them too, as pending until confirmed.
_Avoid_: spending, transaction, purchase

**Category**:
The label on an Expense, chosen from the owner's list (seeded with Food, Transport, Shopping, Bills, Health, Fun and Other). Other is always there, last, and can't be deleted. An Expense keeps the Category name it was saved with.
_Avoid_: tag, type

## Sessions

**Reading Session**:
One stretch of reading a single book, from opening it until it is closed, the device sleeps or the mode changes; only time up to shortly after the last page turn counts.
_Avoid_: reading log, read time

**Focus Session**:
One Pomodoro work phase, with its optional Intent and the Outcome the owner gives when it ends. Breaks are not Focus Sessions.
_Avoid_: pomodoro (for the record), focus block

**Preset**:
One of up to six saved pairs of Pomodoro lengths, no two alike, a work length and a break length, shown by its numbers (such as 25/5). One Preset is always selected and sets the lengths of the next phase started; a phase already running keeps its length.
_Avoid_: profile, mode, template

**Intent**:
What a Focus Session is for: either a Task or one line of free text. Optional.
_Avoid_: goal, purpose

**Outcome**:
The owner's verdict on a finished Focus Session: done, partly or not.
_Avoid_: result, rating
