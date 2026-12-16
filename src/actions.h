#pragma once
#include "common.h"

struct LogLine { wstring text; int kind; };  // 0 info, 1 ok, 2 eroare
struct PowerPlan { GUID guid; wstring name; bool active; };

struct Action {
    const wchar_t* title;
    const wchar_t* desc;
    const wchar_t* button;
    bool admin, danger;
    std::function<wstring()> confirm;  // text de confirmare (gol = fara)
    std::function<void()> run;
    std::atomic<bool> busy{false};
};

extern std::vector<Action*> g_actions;
void actionsInit();
void startAction(Action* a);             // ruleaza in fir separat
void logMsg(const wstring& s, int kind = 0);
std::vector<LogLine> logSnapshot();

std::vector<PowerPlan> powerPlans();
void setPowerPlan(const PowerPlan& p);
void addUltimatePlan();
bool killProcess(DWORD pid, wstring& err);
