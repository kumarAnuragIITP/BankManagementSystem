#include "bank.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <conio.h>
#include <type_traits>
#include <cstdlib>
#include <string>

using namespace bank;

namespace ui {

void line() { std::cout << std::string(68, '-') << '\n'; }
void pause() { std::cout << "\n[enter to continue]"; std::cin.get(); }

template <typename T>
T ask(const std::string& label)
{
    for (;;)
    {
        std::cout << label;
        std::string s;
        if (!std::getline(std::cin, s)) throw std::runtime_error("eof");
        if constexpr (std::is_same_v<T, std::string>)
        {
            if (!s.empty()) return s;
        }
        else if constexpr (std::is_same_v<T, double>)
        {
            try { size_t p; double d = std::stod(s, &p); if (p == s.size()) return d; }
            catch (...) {}
        }
        else if constexpr (std::is_same_v<T, long long>)
        {
            try { size_t p; long long d = std::stoll(s, &p); if (p == s.size()) return d; }
            catch (...) {}
        }
        std::cout << "  ! invalid\n";
    }
}

static bool haveConsole()
{
    DWORD m = 0;
    return GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &m) != 0;
}

static std::string masked(const std::string& label, bool digitsOnly, size_t maxLen)
{
    if (!haveConsole())
    {
        std::cout << label;
        std::string s;
        std::getline(std::cin, s);
        return s;
    }

    std::cout << label;
    std::string s;
    for (;;)
    {
        int c = _getch();
        if (c == 13) break;
        if (c == 8) { if (!s.empty()) { s.pop_back(); std::cout << "\b \b"; } continue; }
        if (c == 0 || c == 224) { _getch(); continue; }
        bool ok = digitsOnly ? (c >= '0' && c <= '9') : (c >= 32 && c <= 126);
        if (ok && s.size() < maxLen) { s.push_back((char)c); std::cout << '*'; }
    }
    std::cout << '\n';
    return s;
}

std::string askPin(const std::string& l)
{
    for (;;)
    {
        std::string s = masked(l, true, 6);
        if (s.size() >= 4) return s;
        std::cout << "  ! PIN must be 4-6 digits\n";
    }
}

std::string askPassword(const std::string& l)
{
    for (;;)
    {
        std::string s = masked(l, false, 64);
        if (!s.empty()) return s;
        std::cout << "  ! password cannot be empty\n";
    }
}

std::string money(double v)
{
    std::ostringstream o;
    o << "Rs " << std::fixed << std::setprecision(2) << v;
    return o.str();
}

std::string statusName(AccStatus s)
{
    switch (s)
    {
    case AccStatus::PENDING_KYC:    return "PENDING KYC";
    case AccStatus::ACTIVE:         return "ACTIVE";
    case AccStatus::DORMANT:        return "DORMANT";
    case AccStatus::FROZEN:         return "FROZEN";
    case AccStatus::CLOSED_PENDING: return "CLOSE PENDING";
    default:                        return "CLOSED";
    }
}

std::string txnName(TxnType t)
{
    switch (t)
    {
    case TxnType::DEPOSIT:        return "DEPOSIT";
    case TxnType::WITHDRAW:       return "WITHDRAW";
    case TxnType::TRANSFER_IN:    return "TRANSFER IN";
    case TxnType::TRANSFER_OUT:   return "TRANSFER OUT";
    case TxnType::CHEQUE_DEPOSIT: return "CHEQUE";
    case TxnType::CARD_PAYMENT:   return "CARD";
    case TxnType::FEE:            return "FEE";
    default:                      return "INTEREST";
    }
}

bool otpGate(const std::string& mobile, const std::string& why)
{
    std::ostringstream o;
    for (int i = 0; i < 6; i++) o << (std::rand() % 10);
    std::string code = o.str();
    std::string tail = mobile.size() > 4 ? mobile.substr(mobile.size() - 4) : mobile;
    std::cout << "\n  OTP sent to ******" << tail << " for " << why
              << "\n  OTP on screen: " << code << '\n';
    return ask<std::string>("  enter OTP: ") == code;
}

}

static Bank g;

static void atmMenu(Account& a, Card& card)
{
    for (;;)
    {
        std::cout << "\n";
        ui::line();
        std::cout << "  " << a.name << "   A/C " << a.accNo << "   "
                  << a.typeName() << "   " << ui::statusName(a.status) << "\n";
        ui::line();
        std::cout << "  1 balance            2 mini statement     3 statement file\n"
                     "  4 cash deposit       5 withdrawal         6 transfer\n"
                     "  7 deposit cheque     8 issue cheque       9 change PIN\n"
                     "  B cheque leaves      C stop cheque        D card purchase\n"
                     "  E pay credit bill    F beneficiaries      G certificate\n"
                     "  0 block card         X exit\n";
        std::string c = ui::ask<std::string>("  choice: ");
        std::string err;

        if (c == "1") { std::cout << "\n  available " << ui::money(a.balance) << '\n'; ui::pause(); }
        else if (c == "2")
        {
            auto all = a.ledger.all();
            size_t start = all.size() > 5 ? all.size() - 5 : 0;
            std::cout << "\n";
            for (size_t i = start; i < all.size(); i++)
                std::cout << "  " << all[i].ts << "  " << std::setw(12)
                          << ui::txnName(all[i].type) << "  "
                          << ui::money(all[i].amount) << "  bal " << all[i].balAfter << '\n';
            ui::pause();
        }
        else if (c == "3")
        {
            std::string f = ui::ask<std::string>("  from YYYY-MM-DD: ");
            std::string t = ui::ask<std::string>("  to   YYYY-MM-DD: ");
            std::cout << "  written " << g.Statement(a, f, t) << '\n';
            ui::pause();
        }
        else if (c == "4")
        {
            double amt = ui::ask<double>("  amount: ");
            std::string kind = ui::ask<std::string>("  cash or cheque (c/h): ");
            g.Deposit(a, amt, "atm deposit", kind == "h");
            std::cout << (kind == "h" ? "  lodged for clearing\n" : "  cash accepted\n");
            ui::pause();
        }
        else if (c == "5")
        {
            double amt = ui::ask<double>("  amount: ");
            if (amt > 10000.0 && !ui::otpGate(a.mobile, "high value withdrawal"))
            { ui::pause(); continue; }
            if (!g.Withdraw(a, amt, "atm withdrawal", err)) std::cout << "  ! " << err << '\n';
            else std::cout << "  dispensed " << ui::money(amt)
                           << "\n  balance " << ui::money(a.balance) << '\n';
            ui::pause();
        }
        else if (c == "6")
        {
            long long to = ui::ask<long long>("  payee account: ");
            double amt = ui::ask<double>("  amount: ");
            if (!ui::otpGate(a.mobile, "fund transfer")) { ui::pause(); continue; }
            if (!g.Transfer(a, to, amt, err)) std::cout << "  ! " << err << '\n';
            else std::cout << "  sent, balance " << ui::money(a.balance) << '\n';
            ui::pause();
        }
        else if (c == "7")
        {
            double amt = ui::ask<double>("  cheque amount: ");
            g.Deposit(a, amt, "cheque at counter", true);
            std::cout << "  lodged for clearing\n";
            ui::pause();
        }
        else if (c == "8")
        {
            double amt = ui::ask<double>("  amount: ");
            std::string payee = ui::ask<std::string>("  payee: ");
            long long id = g.IssueCheque(a, amt, payee, err);
            if (id) std::cout << "  cheque #" << id << " issued from your book\n";
            else    std::cout << "  ! " << err << '\n';
            ui::pause();
        }
        else if (c == "9")
        {
            std::string p1 = ui::askPin("  new PIN: ");
            std::string p2 = ui::askPin("  confirm: ");
            if (p1 != p2) { std::cout << "  mismatch\n"; ui::pause(); continue; }
            card.pinH = hashSecret(p1);
            g.Persist();
            std::cout << "  PIN updated\n";
            ui::pause();
        }
        else if (c == "B")
        {
            std::cout << "\n  unused leaves: " << a.freeLeaves() << '\n';
            for (const auto& b : a.books)
                std::cout << "  book " << b.bookNo << "  " << b.used << "/" << b.leaves
                          << (b.blocked ? "  [BLOCKED]" : "") << '\n';
            ui::pause();
        }
        else if (c == "C")
        {
            long long id = ui::ask<long long>("  cheque id: ");
            if (!g.StopCheque(id, err)) std::cout << "  ! " << err << '\n';
            else std::cout << "  stopped\n";
            ui::pause();
        }
        else if (c == "D")
        {
            double amt = ui::ask<double>("  amount: ");
            std::string merchant = ui::ask<std::string>("  merchant: ");
            if (!g.CardPurchase(a, card, amt, merchant, err)) std::cout << "  ! " << err << '\n';
            else std::cout << "  approved\n";
            ui::pause();
        }
        else if (c == "E")
        {
            if (!a.creditCard()) { std::cout << "  no credit card\n"; ui::pause(); continue; }
            std::cout << "  outstanding " << ui::money(a.creditCard()->outstanding) << '\n';
            double amt = ui::ask<double>("  pay amount: ");
            if (!g.PayCreditBill(a, amt, err)) std::cout << "  ! " << err << '\n';
            else std::cout << "  bill reduced\n";
            ui::pause();
        }
        else if (c == "F")
        {
            std::cout << "\n";
            if (a.benes.empty()) std::cout << "  none\n";
            for (const auto& b : a.benes)
                std::cout << "  " << b.accNo << "  " << b.name
                          << (b.standing ? "  [standing]" : "") << '\n';
            std::string act = ui::ask<std::string>("  add/remove/stand/none: ");
            if (act == "add")
            {
                long long t = ui::ask<long long>("  account: ");
                std::string l = ui::ask<std::string>("  label: ");
                if (!g.AddBeneficiary(a, t, l, err)) std::cout << "  ! " << err << '\n';
            }
            else if (act == "remove")
            {
                long long t = ui::ask<long long>("  account: ");
                g.RemoveBeneficiary(a, t);
            }
            else if (act == "stand")
            {
                long long t = ui::ask<long long>("  account: ");
                for (auto& b : a.benes)
                    if (b.accNo == t)
                    {
                        b.standing = !b.standing;
                        if (b.standing)
                        {
                            b.amount = ui::ask<double>("  monthly amount: ");
                            b.day = (int)ui::ask<long long>("  day of month: ");
                        }
                        g.Persist();
                    }
            }
            ui::pause();
        }
        else if (c == "G")
        {
            std::cout << "  written " << g.Certificate(a) << '\n';
            ui::pause();
        }
        else if (c == "0")
        {
            if (!ui::otpGate(a.mobile, "card block")) { ui::pause(); continue; }
            g.BlockCard(card);
            std::cout << "  card blocked\n";
            ui::pause();
        }
        else if (c == "x" || c == "X") return;
    }
}

static void atmSession()
{
    ui::line();
    std::cout << "  INSERT CARD\n";
    ui::line();
    std::string no = ui::ask<std::string>("  card number: ");
    if (!valid::luhn(no)) { std::cout << "  ! invalid card\n"; ui::pause(); return; }

    Account* a = g.FindByCard(no);
    if (!a) { std::cout << "  ! card not recognised\n"; ui::pause(); return; }

    Card* card = nullptr;
    for (auto& c : a->cards) if (c.number == no) card = &c;
    if (!card) return;
    if (card->blocked) { std::cout << "  ! card blocked\n"; ui::pause(); return; }
    if (a->status != AccStatus::ACTIVE)
    { std::cout << "  ! account " << ui::statusName(a->status) << '\n'; ui::pause(); return; }

    int tries = 0;
    while (tries < 3)
    {
        std::string pin = ui::askPin("  PIN: ");
        if (hashSecret(pin) == card->pinH) break;
        tries++;
        std::cout << "  wrong PIN (" << 3 - tries << " left)\n";
    }
    if (tries == 3)
    {
        g.BlockCard(*card);
        g.Audit("atm", "card blocked after 3 bad PINs " + no);
        std::cout << "  card blocked\n";
        ui::pause();
        return;
    }
    g.Audit("atm", "card login " + no);
    atmMenu(*a, *card);
}

static void show(Account& a)
{
    ui::line();
    std::cout << "  A/C " << a.accNo << "  " << a.typeName() << "  "
              << ui::statusName(a.status) << '\n'
              << "  " << a.name << "  " << a.mobile << "  " << a.email << '\n'
              << "  balance " << ui::money(a.balance)
              << "  kyc due " << a.kycDue
              << "  leaves " << a.freeLeaves() << '\n';
    if (!a.nomineeName.empty())
        std::cout << "  nominee " << a.nomineeName << " (" << a.nomineeRel << ")\n";
    if (a.debitCard()) std::cout << "  debit  " << a.debitCard()->number
                                 << (a.debitCard()->blocked ? " [BLOCKED]" : "") << '\n';
    if (a.creditCard()) std::cout << "  credit " << a.creditCard()->number
                                  << " o/s " << ui::money(a.creditCard()->outstanding) << '\n';
    ui::line();
}

static void adminOpen()
{
    std::string name = ui::ask<std::string>("  full name: ");
    std::string mobile = ui::ask<std::string>("  mobile: ");
    while (!valid::mobile(mobile)) mobile = ui::ask<std::string>("  retry mobile: ");
    std::string email = ui::ask<std::string>("  email: ");
    while (!valid::email(email)) email = ui::ask<std::string>("  retry email: ");
    std::string addr = ui::ask<std::string>("  address: ");
    std::string aad = ui::ask<std::string>("  aadhaar: ");
    while (!valid::aadhaar(aad)) aad = ui::ask<std::string>("  retry aadhaar: ");
    std::string pan = ui::ask<std::string>("  PAN: ");
    while (!valid::pan(pan)) pan = ui::ask<std::string>("  retry PAN: ");
    std::string photo = ui::ask<std::string>("  photo path (blank none): ");
    int t = (int)ui::ask<long long>("  type 1 savings 2 current: ");
    double opening = ui::ask<double>("  opening deposit: ");
    std::string pin = ui::askPin("  set PIN: ");

    long long no = g.Open(name, mobile, email, addr, aad, pan, photo,
                          t == 2 ? AccType::CURRENT : AccType::SAVINGS, opening, pin);
    std::cout << "\n  account " << no << " created, PENDING KYC until "
              << addDays(nowDate(), 90) << '\n';
    ui::pause();
}

static void adminList(std::vector<Account*> all)
{
    ui::line();
    std::cout << "  " << all.size() << " accounts\n";
    for (auto* a : all)
        std::cout << "  " << a->accNo << "  " << std::setw(22) << std::left
                  << a->name.substr(0, 22) << std::right << "  " << std::setw(13)
                  << ui::statusName(a->status) << "  " << ui::money(a->balance) << '\n';
    ui::line();
    ui::pause();
}

static void adminMenu()
{
    for (;;)
    {
        std::cout << "\n";
        ui::line();
        std::cout << "  ADMIN CONSOLE\n";
        ui::line();
        std::cout << "  1 open          2 list          3 search\n"
                     "  4 approve KYC   5 deposit       6 withdraw\n"
                     "  7 clear/bounce  8 debit card    9 credit card\n"
                     "  B issue book    C stop cheque   D close request\n"
                     "  P purge         R revive        F freeze toggle\n"
                     "  U unblock card  O nominee       G beneficiaries\n"
                     "  S statement     T certificate   I interest\n"
                     "  M monthly fee   N run standing  A audit\n"
                     "  Y admin pass    X exit\n";
        std::string c = ui::ask<std::string>("  choice: ");

        if (c == "1") { adminOpen(); continue; }
        if (c == "2") { adminList(g.All()); continue; }
        if (c == "3") { adminList(g.Search(ui::ask<std::string>("  name/mobile/email: "))); continue; }
        if (c == "A")
        {
            std::ifstream in("data\\audit.log");
            std::string l;
            std::vector<std::string> tail;
            while (std::getline(in, l)) { tail.push_back(l); if (tail.size() > 25) tail.erase(tail.begin()); }
            for (auto& s : tail) std::cout << "  " << s << '\n';
            ui::pause();
            continue;
        }
        if (c == "Y")
        {
            std::string p = ui::askPassword("  new admin password: ");
            std::string err;
            if (!g.AdminSetPass(p, err)) { std::cout << "  ! " << err << '\n'; ui::pause(); continue; }
            std::cout << "  password changed\n";
            ui::pause();
            continue;
        }
        if (c == "I") { g.RunInterest(); std::cout << "  done\n"; ui::pause(); continue; }
        if (c == "M") { g.RunMonthlyFee(); std::cout << "  done\n"; ui::pause(); continue; }
        if (c == "N") { g.RunStanding(); std::cout << "  done\n"; ui::pause(); continue; }
        if (c == "X") return;

        if (c == "S" || c == "T")
        {
            long long no = ui::ask<long long>("  account: ");
            Account* a = g.Find(no);
            if (!a) { std::cout << "  ! not found\n"; ui::pause(); continue; }
            if (c == "T") std::cout << "  written " << g.Certificate(*a) << '\n';
            else
            {
                std::string f = ui::ask<std::string>("  from YYYY-MM-DD: ");
                std::string t = ui::ask<std::string>("  to   YYYY-MM-DD: ");
                std::cout << "  written " << g.Statement(*a, f, t) << '\n';
            }
            ui::pause();
            continue;
        }

        long long no = ui::ask<long long>("  account: ");
        Account* a = g.Find(no);
        if (!a) { std::cout << "  ! not found\n"; ui::pause(); continue; }
        g.Refresh(*a);
        show(*a);
        std::string err;

        if (c == "4") { g.ApproveKyc(*a); std::cout << "  KYC approved\n"; ui::pause(); }
        else if (c == "5")
        {
            double amt = ui::ask<double>("  amount: ");
            std::string k = ui::ask<std::string>("  cash or cheque (c/h): ");
            g.Deposit(*a, amt, "branch deposit", k == "h");
            std::cout << "  posted\n";
            ui::pause();
        }
        else if (c == "6")
        {
            double amt = ui::ask<double>("  amount: ");
            if (!g.Withdraw(*a, amt, "branch withdrawal", err)) std::cout << "  ! " << err << '\n';
            else std::cout << "  paid, balance " << ui::money(a->balance) << '\n';
            ui::pause();
        }
        else if (c == "7")
        {
            long long id = ui::ask<long long>("  cheque id: ");
            std::string k = ui::ask<std::string>("  clear or bounce (c/b): ");
            if (!g.VerifyCheque(id, k == "c", err)) std::cout << "  ! " << err << '\n';
            else std::cout << "  settled\n";
            ui::pause();
        }
        else if (c == "8" || c == "9")
        {
            std::string pin = ui::askPin("  card PIN: ");
            Card* card = g.IssueCard(*a, c == "8" ? CardType::DEBIT : CardType::CREDIT, pin, err);
            if (card) std::cout << "  card " << card->number << " issued\n";
            else      std::cout << "  ! " << err << '\n';
            ui::pause();
        }
        else if (c == "B")
        {
            int n = (int)ui::ask<long long>("  leaves (10-100): ");
            long long id = g.IssueChequeBook(*a, n, err);
            if (id) std::cout << "  book issued\n";
            else    std::cout << "  ! " << err << '\n';
            ui::pause();
        }
        else if (c == "C")
        {
            long long id = ui::ask<long long>("  cheque id: ");
            if (!g.StopCheque(id, err)) std::cout << "  ! " << err << '\n';
            else std::cout << "  stopped\n";
            ui::pause();
        }
        else if (c == "D")
        {
            if (g.CloseRequest(*a)) std::cout << "  closure logged, purge after 30 days\n";
            else std::cout << "  already pending\n";
            ui::pause();
        }
        else if (c == "P")
        {
            if (g.FinalDelete(*a)) std::cout << "  purged\n";
            else std::cout << "  ! needs CLOSE PENDING and 30 days\n";
            ui::pause();
        }
        else if (c == "R")
        {
            std::string m = ui::ask<std::string>("  new mobile: ");
            std::string e = ui::ask<std::string>("  new email: ");
            if (g.Revive(*a, m, e)) std::cout << "  revived\n";
            else std::cout << "  ! failed\n";
            ui::pause();
        }
        else if (c == "F")
        {
            bool on = a->status == AccStatus::ACTIVE;
            if (g.Freeze(*a, on)) std::cout << (on ? "  frozen\n" : "  unfrozen\n");
            else std::cout << "  ! wrong state\n";
            ui::pause();
        }
        else if (c == "U")
        {
            int k = (int)ui::ask<long long>("  1 debit 2 credit: ");
            Card* card = k == 1 ? a->debitCard() : a->creditCard();
            if (card) { g.UnblockCard(*card); std::cout << "  unblocked\n"; }
            else std::cout << "  ! no such card\n";
            ui::pause();
        }
        else if (c == "O")
        {
            std::string n = ui::ask<std::string>("  nominee name: ");
            std::string r = ui::ask<std::string>("  relation: ");
            std::string m = ui::ask<std::string>("  nominee mobile: ");
            if (g.SetNominee(*a, n, r, m, err)) std::cout << "  saved\n";
            else std::cout << "  ! " << err << '\n';
            ui::pause();
        }
        else if (c == "G")
        {
            long long t = ui::ask<long long>("  account: ");
            if (g.AddBeneficiary(*a, t, ui::ask<std::string>("  label: "), err))
                std::cout << "  added\n";
            else std::cout << "  ! " << err << '\n';
            ui::pause();
        }
        else ui::pause();
    }
}

int main(int argc, char** argv)
{
    std::srand((unsigned)std::time(nullptr));
    std::cout << "\n";
    ui::line();
    std::cout << "  LOCAL BANK\n";
    ui::line();

    g.Init();

    if (argc > 1 && std::string(argv[1]) == "--reset-admin")
    {
        g.ResetAdmin();
        return 0;
    }

    g.Sweep();

    for (;;)
    {
        std::cout << "\n  1 ATM   2 ADMIN   3 QUIT\n";
        std::string c = ui::ask<std::string>("  choice: ");
        if (c == "1") atmSession();
        else if (c == "2")
        {
            std::string p = ui::askPassword("  admin password: ");
            if (g.AdminCheck(p)) { g.Audit("admin", "console login"); adminMenu(); }
            else { std::cout << "  ! denied\n"; ui::pause(); }
        }
        else if (c == "3") break;
    }
    g.Persist();
    std::cout << "  bye\n";
    return 0;
}