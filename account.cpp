#include "bank.h"
#include <direct.h>
#include <cstdio>
#include <cmath>

namespace bank {

namespace {
const char* SALT = "local-bank-salt-2024";
const char* DEFAULT_PASS = "Admin@2024";

uint64_t fnv(const std::string& s, uint64_t h)
{
    for (unsigned char c : s) { h ^= c; h *= 1099511628211ULL; }
    return h;
}

std::string hex64(uint64_t v)
{
    std::ostringstream o;
    o << std::hex << std::setw(16) << std::setfill('0') << v;
    return o.str();
}

std::mt19937_64& rng()
{
    static std::mt19937_64 g(std::random_device{}());
    return g;
}

std::string randomDigits(int n)
{
    std::string s;
    std::uniform_int_distribution<int> d(0, 9);
    for (int i = 0; i < n; i++) s.push_back((char)('0' + d(rng())));
    return s;
}
}

std::string hashSecret(const std::string& value)
{
    std::string seed = std::string(SALT) + value + SALT;
    uint64_t h = 1469598103934665603ULL;
    h = fnv(seed, h);
    for (int i = 0; i < 20000; i++) h = fnv(hex64(h), h);
    return hex64(h) + hex64(fnv(value + "|pepper", h));
}

std::string hashSalted(const std::string& salt, const std::string& value)
{
    std::string seed = salt + "|" + value + "|" + SALT;
    uint64_t h = 1469598103934665603ULL;
    h = fnv(seed, h);
    for (int i = 0; i < 40000; i++) h = fnv(hex64(h), h);
    return hex64(h) + hex64(fnv(value + salt, h));
}

std::string makeSalt()
{
    std::uniform_int_distribution<int> d(0, 15);
    const char* hex = "0123456789abcdef";
    std::string s;
    for (int i = 0; i < 16; i++) s.push_back(hex[d(rng())]);
    return s;
}

bool strongPassword(const std::string& s)
{
    if (s.size() < 8) return false;
    bool up = false, lo = false, di = false, sy = false;
    for (char c : s)
    {
        if (c >= 'A' && c <= 'Z') up = true;
        else if (c >= 'a' && c <= 'z') lo = true;
        else if (c >= '0' && c <= '9') di = true;
        else sy = true;
    }
    return up && lo && di && sy;
}

static std::tm tmFromDate(const std::string& date)
{
    std::tm t{};
    sscanf(date.c_str(), "%d-%d-%d", &t.tm_year, &t.tm_mon, &t.tm_mday);
    t.tm_year -= 1900; t.tm_mon -= 1;
    t.tm_hour = 12; t.tm_isdst = -1;
    return t;
}

std::string nowDate()
{
    std::time_t t = std::time(nullptr);
    std::tm lt = *std::localtime(&t);
    char b[16];
    strftime(b, sizeof b, "%Y-%m-%d", &lt);
    return b;
}

std::string nowStamp()
{
    std::time_t t = std::time(nullptr);
    std::tm lt = *std::localtime(&t);
    char b[24];
    strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", &lt);
    return b;
}

std::string addDays(const std::string& date, int days)
{
    std::tm t = tmFromDate(date);
    t.tm_mday += days;
    std::time_t x = std::mktime(&t);
    std::tm out = *std::localtime(&x);
    char b[16];
    strftime(b, sizeof b, "%Y-%m-%d", &out);
    return b;
}

int daysBetween(const std::string& a, const std::string& b)
{
    std::tm ta = tmFromDate(a), tb = tmFromDate(b);
    return (int)std::difftime(std::mktime(&tb), std::mktime(&ta)) / 86400;
}

namespace valid {

bool aadhaar(const std::string& s)
{
    if (s.size() != 12) return false;
    if (s[0] < '2' || s[0] > '9') return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    int sum = 0;
    for (size_t i = 0; i < s.size(); i++)
        sum += (s[i] - '0') * (int)(i % 2 ? 2 : 1);
    return sum % 10 == (s.back() - '0');
}

bool pan(const std::string& s)
{
    if (s.size() != 10) return false;
    for (int i = 0; i < 5; i++) if (s[i] < 'A' || s[i] > 'Z') return false;
    for (int i = 5; i < 9; i++) if (s[i] < '0' || s[i] > '9') return false;
    return s[9] >= 'A' && s[9] <= 'Z';
}

bool mobile(const std::string& s)
{
    if (s.size() != 10) return false;
    if (s[0] < '6' || s[0] > '9') return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    return true;
}

bool email(const std::string& s)
{
    size_t at = s.find('@'), dot = s.rfind('.');
    return at != std::string::npos && at > 0 && dot != std::string::npos &&
           dot > at + 1 && dot < s.size() - 1;
}

bool luhn(const std::string& s)
{
    if (s.size() < 12) return false;
    int sum = 0; bool dbl = false;
    for (int i = (int)s.size() - 1; i >= 0; i--)
    {
        if (s[i] < '0' || s[i] > '9') return false;
        int d = s[i] - '0';
        if (dbl) { d *= 2; if (d > 9) d -= 9; }
        sum += d; dbl = !dbl;
    }
    return sum % 10 == 0;
}

}

void Account::post(TxnType t, double amt, const std::string& note)
{
    Transaction tx;
    tx.id = (long long)ledger.size() + 1;
    tx.ts = nowStamp();
    tx.type = t; tx.amount = amt; tx.balAfter = balance; tx.note = note;
    ledger.add(tx);
    lastActive = nowDate();
}

bool Account::debit(double amt, TxnType t, const std::string& note)
{
    if (amt <= 0 || balance - amt < minBalance()) return false;
    balance -= amt;
    post(t, amt, note);
    return true;
}

void Account::credit(double amt, TxnType t, const std::string& note)
{
    balance += amt;
    post(t, amt, note);
}

Card* Account::debitCard()
{
    for (auto& c : cards) if (c.type == CardType::DEBIT) return &c;
    return nullptr;
}

Card* Account::creditCard()
{
    for (auto& c : cards) if (c.type == CardType::CREDIT) return &c;
    return nullptr;
}

int Account::freeLeaves() const
{
    int n = 0;
    for (const auto& b : books) if (!b.blocked) n += b.leaves - b.used;
    return n;
}

std::string Account::serialize() const
{
    std::ostringstream o;
    o << accNo << '|' << (int)type << '|' << (int)status << '|' << name << '|'
      << mobile << '|' << email << '|' << address << '|' << photo << '|'
      << aadhaarH << '|' << panH << '|' << pinH << '|' << std::fixed
      << std::setprecision(2) << balance << '|' << openedOn << '|' << kycDue << '|'
      << lastActive << '|' << closeReq << '|' << dormantOn << '|'
      << nomineeName << '|' << nomineeRel << '|' << nomineeMobile << '|';

    o << ledger.size() << '|';
    for (const auto& t : ledger.all())
        o << t.id << ',' << t.ts << ',' << (int)t.type << ',' << t.amount << ','
          << t.balAfter << ',' << t.note << ';';
    o << '|' << cheques.size() << '|';
    for (const auto& c : cheques)
        o << c.id << ',' << c.amount << ',' << c.payee << ',' << c.status << ','
          << c.issuedOn << ',' << c.hash << ',' << c.bookNo << ',' << c.leafNo << ';';
    o << '|' << cards.size() << '|';
    for (const auto& c : cards)
        o << c.number << ',' << c.pinH << ',' << (int)c.type << ','
          << (c.blocked ? 1 : 0) << ',' << c.issuedOn << ',' << c.limit << ','
          << c.outstanding << ';';
    o << '|' << books.size() << '|';
    for (const auto& b : books)
        o << b.id << ',' << b.bookNo << ',' << b.leaves << ',' << b.used << ','
          << b.issuedOn << ',' << (b.blocked ? 1 : 0) << ';';
    o << '|' << benes.size() << '|';
    for (const auto& b : benes)
        o << b.accNo << ',' << b.name << ',' << (b.standing ? 1 : 0) << ','
          << b.amount << ',' << b.day << ';';
    return o.str();
}

static std::vector<std::string> splitPipe(const std::string& s)
{
    std::vector<std::string> out;
    std::string cur;
    for (char c : s)
    {
        if (c == '|') { out.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}

static std::vector<std::string> splitChar(const std::string& s, char d)
{
    std::vector<std::string> out;
    std::string cur;
    for (char c : s)
    {
        if (c == d) { out.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

std::unique_ptr<Account> Account::deserialize(const std::string& line)
{
    auto f = splitPipe(line);
    if (f.size() < 30) return nullptr;

    try
    {
        std::unique_ptr<Account> a;
        if (std::stoi(f[1]) == (int)AccType::CURRENT) a.reset(new CurrentAccount);
        else                                          a.reset(new SavingsAccount);

        a->accNo = std::stoll(f[0]);
        a->status = (AccStatus)std::stoi(f[2]);
        a->name = f[3]; a->mobile = f[4]; a->email = f[5];
        a->address = f[6]; a->photo = f[7];
        a->aadhaarH = f[8]; a->panH = f[9]; a->pinH = f[10];
        a->balance = std::stod(f[11]);
        a->openedOn = f[12]; a->kycDue = f[13]; a->lastActive = f[14];
        a->closeReq = f[15]; a->dormantOn = f[16];
        a->nomineeName = f[17]; a->nomineeRel = f[18]; a->nomineeMobile = f[19];

        for (const auto& rec : splitChar(f[21], ';'))
        {
            auto p = splitChar(rec, ',');
            if (p.size() < 6) continue;
            Transaction t;
            t.id = std::stoll(p[0]); t.ts = p[1];
            t.type = (TxnType)std::stoi(p[2]);
            t.amount = std::stod(p[3]); t.balAfter = std::stod(p[4]); t.note = p[5];
            a->ledger.add(t);
        }
        for (const auto& rec : splitChar(f[23], ';'))
        {
            auto p = splitChar(rec, ',');
            if (p.size() < 8) continue;
            Cheque c;
            c.id = std::stoll(p[0]); c.amount = std::stod(p[1]); c.payee = p[2];
            c.status = p[3]; c.issuedOn = p[4]; c.hash = p[5];
            c.bookNo = p[6]; c.leafNo = std::stoi(p[7]);
            a->cheques.push_back(c);
        }
        for (const auto& rec : splitChar(f[25], ';'))
        {
            auto p = splitChar(rec, ',');
            if (p.size() < 7) continue;
            Card c;
            c.number = p[0]; c.pinH = p[1];
            c.type = (CardType)std::stoi(p[2]);
            c.blocked = p[3] == "1"; c.issuedOn = p[4];
            c.limit = std::stod(p[5]); c.outstanding = std::stod(p[6]);
            a->cards.push_back(c);
        }
        for (const auto& rec : splitChar(f[27], ';'))
        {
            auto p = splitChar(rec, ',');
            if (p.size() < 6) continue;
            ChequeBook b;
            b.id = std::stoll(p[0]); b.bookNo = p[1];
            b.leaves = std::stoi(p[2]); b.used = std::stoi(p[3]);
            b.issuedOn = p[4]; b.blocked = p[5] == "1";
            a->books.push_back(b);
        }
        for (const auto& rec : splitChar(f[29], ';'))
        {
            auto p = splitChar(rec, ',');
            if (p.size() < 5) continue;
            Beneficiary b;
            b.accNo = std::stoll(p[0]); b.name = p[1];
            b.standing = p[2] == "1"; b.amount = std::stod(p[3]);
            b.day = std::stoi(p[4]);
            a->benes.push_back(b);
        }
        return a;
    }
    catch (...) { return nullptr; }
}

void Bank::SaveAdmin()
{
    std::ofstream out("data\\admin.txt", std::ios::trunc);
    out << m_adminSalt << ':' << m_adminH;
}

void Bank::LoadAdmin()
{
    std::ifstream in("data\\admin.txt");
    std::string line;
    if (in.good() && std::getline(in, line))
    {
        size_t c = line.find(':');
        if (c != std::string::npos && c >= 16 && line.size() - c > 32)
        {
            m_adminSalt = line.substr(0, c);
            m_adminH = line.substr(c + 1);
        }
    }

    if (m_adminSalt.size() < 16 || m_adminH.size() < 32)
    {
        m_adminSalt = makeSalt();
        m_adminH = hashSalted(m_adminSalt, DEFAULT_PASS);
        SaveAdmin();
        std::cout << "\n[setup] default admin password: " << DEFAULT_PASS << "\n";
    }
}

void Bank::ResetAdmin()
{
    m_adminSalt = makeSalt();
    m_adminH = hashSalted(m_adminSalt, DEFAULT_PASS);
    SaveAdmin();
    Audit("system", "admin credential reset");
    std::cout << "[reset] admin password is now " << DEFAULT_PASS << "\n";
}

bool Bank::AdminCheck(const std::string& pass)
{
    if (m_adminH.empty() || m_adminSalt.empty()) return false;
    return hashSalted(m_adminSalt, pass) == m_adminH;
}

bool Bank::AdminSetPass(const std::string& pass, std::string& err)
{
    if (!strongPassword(pass))
    {
        err = "need 8+ chars with upper, lower, digit and symbol";
        return false;
    }
    m_adminSalt = makeSalt();
    m_adminH = hashSalted(m_adminSalt, pass);
    SaveAdmin();
    Audit("admin", "admin password rotated");
    return true;
}

void Bank::Init()
{
    _mkdir("data");
    _mkdir("data\\statements");
    _mkdir("data\\photos");
    _mkdir("data\\certificates");

    LoadAdmin();

    std::ifstream in("data\\accounts.db");
    std::string line;
    while (std::getline(in, line))
    {
        if (line.empty()) continue;
        auto a = Account::deserialize(line);
        if (!a) continue;
        for (const auto& c : a->cheques) m_chqSeq = std::max(m_chqSeq, c.id + 1);
        for (const auto& b : a->books)   m_bookSeq = std::max(m_bookSeq, b.id + 1);
        m_accs.push_back(std::move(a));
    }
    Audit("system", "bank initialised, " + std::to_string(m_accs.size()) + " accounts");
}

void Bank::Persist()
{
    std::ofstream out("data\\accounts.db", std::ios::trunc);
    for (const auto& a : m_accs) out << a->serialize() << '\n';
}

void Bank::Audit(const std::string& actor, const std::string& action)
{
    std::ofstream out("data\\audit.log", std::ios::app);
    out << nowStamp() << " | " << actor << " | " << action << '\n';
}

Account* Bank::Find(long long accNo)
{
    for (auto& a : m_accs) if (a->accNo == accNo) return a.get();
    return nullptr;
}

Account* Bank::FindByCard(const std::string& cardNo)
{
    for (auto& a : m_accs)
        for (auto& c : a->cards)
            if (c.number == cardNo) return a.get();
    return nullptr;
}

std::vector<Account*> Bank::All()
{
    std::vector<Account*> out;
    for (auto& a : m_accs) out.push_back(a.get());
    return out;
}

std::vector<Account*> Bank::Search(const std::string& needle)
{
    std::vector<Account*> out;
    std::string n = needle;
    for (auto& c : n) c = (char)std::toupper((unsigned char)c);
    for (auto& a : m_accs)
    {
        std::string hay = a->name + " " + a->mobile + " " + a->email;
        for (auto& c : hay) c = (char)std::toupper((unsigned char)c);
        if (hay.find(n) != std::string::npos) out.push_back(a.get());
    }
    return out;
}

long long Bank::Open(const std::string& name, const std::string& mobile,
                     const std::string& email, const std::string& address,
                     const std::string& aadhaar, const std::string& pan,
                     const std::string& photo, AccType type, double opening,
                     const std::string& pin)
{
    std::unique_ptr<Account> a;
    if (type == AccType::CURRENT) a.reset(new CurrentAccount);
    else                          a.reset(new SavingsAccount);

    do { a->accNo = std::stoll("5" + randomDigits(9)); } while (Find(a->accNo));

    a->name = name; a->mobile = mobile; a->email = email; a->address = address;
    a->photo = photo;
    a->aadhaarH = hashSecret(aadhaar);
    a->panH = hashSecret(pan);
    a->pinH = hashSecret(pin);
    a->balance = opening;
    a->openedOn = nowDate();
    a->lastActive = nowDate();
    a->kycDue = addDays(nowDate(), 90);
    a->status = AccStatus::PENDING_KYC;

    long long no = a->accNo;
    m_accs.push_back(std::move(a));

    if (opening > 0) Find(no)->post(TxnType::DEPOSIT, opening, "opening deposit");
    Audit("admin", "opened account " + std::to_string(no));
    Persist();
    return no;
}

bool Bank::Deposit(Account& a, double amt, const std::string& note, bool cheque)
{
    if (amt <= 0) return false;
    if (cheque)
    {
        Cheque c;
        c.id = m_chqSeq++;
        c.amount = amt;
        c.payee = a.name;
        c.status = "PENDING";
        c.issuedOn = nowDate();
        c.hash = hashSecret(std::to_string(c.id) + note);
        a.cheques.push_back(c);
        Audit("system", "cheque deposit pending on " + std::to_string(a.accNo));
    }
    else
    {
        a.credit(amt, TxnType::DEPOSIT, note);
        Audit("system", "cash deposit " + std::to_string((long long)amt) +
                        " to " + std::to_string(a.accNo));
    }
    Persist();
    return true;
}

double Bank::WithdrawnToday(Account& a)
{
    std::string today = nowDate();
    double sum = 0;
    for (const auto& t : a.ledger.all())
        if (t.type == TxnType::WITHDRAW && t.ts.substr(0, 10) == today) sum += t.amount;
    return sum;
}

bool Bank::Withdraw(Account& a, double amt, const std::string& note, std::string& err)
{
    if (amt <= 0) { err = "amount must be positive"; return false; }
    if (std::fmod(amt, 100.0) != 0.0) { err = "multiples of 100 only"; return false; }
    if (a.status != AccStatus::ACTIVE) { err = "account not active"; return false; }
    if (WithdrawnToday(a) + amt > 50000.0) { err = "daily limit 50000 exceeded"; return false; }
    if (!a.debit(amt, TxnType::WITHDRAW, note))
    {
        err = "insufficient funds (min balance " + std::to_string((int)a.minBalance()) + ")";
        return false;
    }
    Audit("customer", "withdraw " + std::to_string((long long)amt) +
                      " from " + std::to_string(a.accNo));
    Persist();
    return true;
}

bool Bank::Transfer(Account& from, long long toNo, double amt, std::string& err)
{
    if (from.accNo == toNo) { err = "same account"; return false; }
    if (amt <= 0) { err = "amount must be positive"; return false; }
    if (amt > 200000.0) { err = "single transfer cap 200000"; return false; }
    Account* to = Find(toNo);
    if (!to) { err = "destination not found"; return false; }
    if (to->status != AccStatus::ACTIVE) { err = "destination not active"; return false; }
    if (!from.debit(amt, TxnType::TRANSFER_OUT, "to " + std::to_string(toNo)))
    {
        err = "insufficient funds";
        return false;
    }
    to->credit(amt, TxnType::TRANSFER_IN, "from " + std::to_string(from.accNo));
    Audit("customer", "transfer " + std::to_string((long long)amt) + " " +
                      std::to_string(from.accNo) + "->" + std::to_string(toNo));
    Persist();
    return true;
}

long long Bank::IssueChequeBook(Account& a, int leaves, std::string& err)
{
    if (a.status != AccStatus::ACTIVE) { err = "account must be active"; return 0; }
    if (leaves < 10 || leaves > 100) { err = "leaves must be 10-100"; return 0; }
    ChequeBook b;
    b.id = m_bookSeq++;
    b.bookNo = std::to_string(a.accNo) + "-" + std::to_string(b.id);
    b.leaves = leaves;
    b.issuedOn = nowDate();
    a.books.push_back(b);
    Audit("admin", "cheque book " + b.bookNo + " issued");
    Persist();
    return b.id;
}

long long Bank::IssueCheque(Account& a, double amt, const std::string& payee,
                            std::string& err)
{
    if (amt <= 0) { err = "amount must be positive"; return 0; }
    if (a.balance < amt) { err = "amount exceeds balance"; return 0; }

    ChequeBook* book = nullptr;
    for (auto& b : a.books)
        if (!b.blocked && b.used < b.leaves) { book = &b; break; }
    if (!book) { err = "no cheque leaves left, request a book"; return 0; }

    Cheque c;
    c.id = m_chqSeq++;
    c.amount = amt;
    c.payee = payee;
    c.issuedOn = nowDate();
    c.bookNo = book->bookNo;
    c.leafNo = ++book->used;
    c.hash = hashSecret(std::to_string(c.id) + payee + nowStamp());
    a.cheques.push_back(c);

    Audit("customer", "cheque " + c.bookNo + "/" + std::to_string(c.leafNo) + " issued");
    Persist();
    return c.id;
}

bool Bank::StopCheque(long long chequeId, std::string& err)
{
    for (auto& a : m_accs)
        for (auto& c : a->cheques)
        {
            if (c.id != chequeId) continue;
            if (c.status != "ISSUED") { err = "only ISSUED cheques can be stopped"; return false; }
            c.status = "STOPPED";
            Audit("customer", "cheque " + std::to_string(chequeId) + " stopped");
            Persist();
            return true;
        }
    err = "cheque not found";
    return false;
}

bool Bank::VerifyCheque(long long chequeId, bool clear, std::string& err)
{
    for (auto& a : m_accs)
        for (auto& c : a->cheques)
        {
            if (c.id != chequeId) continue;
            if (c.status != "ISSUED" && c.status != "PENDING")
            { err = "cheque already settled"; return false; }
            if (c.hash.empty()) { err = "cheque hash missing"; return false; }

            if (!clear)
            {
                c.status = "BOUNCED";
                Audit("admin", "cheque bounced");
                Persist();
                return true;
            }

            if (c.status == "PENDING")
                a->credit(c.amount, TxnType::CHEQUE_DEPOSIT, "cheque cleared " +
                          c.bookNo + "/" + std::to_string(c.leafNo));
            else if (!a->debit(c.amount, TxnType::CHEQUE_DEPOSIT, "cheque paid " +
                               c.bookNo + "/" + std::to_string(c.leafNo)))
            { err = "funds unavailable"; return false; }

            c.status = "CLEARED";
            Audit("admin", "cheque " + std::to_string(chequeId) + " cleared");
            Persist();
            return true;
        }
    err = "cheque not found";
    return false;
}

Card* Bank::IssueCard(Account& a, CardType t, const std::string& pin, std::string& err)
{
    if (a.status != AccStatus::ACTIVE) { err = "account must be active"; return nullptr; }
    if (t == CardType::DEBIT && a.debitCard()) { err = "debit card exists"; return nullptr; }
    if (t == CardType::CREDIT && a.creditCard()) { err = "credit card exists"; return nullptr; }

    std::string body = (t == CardType::DEBIT ? "4" : "5") + randomDigits(14);
    int sum = 0; bool dbl = true;
    for (int i = (int)body.size() - 1; i >= 0; i--)
    {
        int d = body[i] - '0';
        if (dbl) { d *= 2; if (d > 9) d -= 9; }
        sum += d; dbl = !dbl;
    }
    int chk = (10 - sum % 10) % 10;

    Card c;
    c.number = body + (char)('0' + chk);
    c.pinH = hashSecret(pin);
    c.type = t;
    c.issuedOn = nowDate();
    c.limit = (t == CardType::DEBIT) ? 50000.0 : 200000.0;
    a.cards.push_back(c);

    Audit("admin", std::string("card issued ") +
                   (t == CardType::DEBIT ? "DEBIT " : "CREDIT ") +
                   std::to_string(a.accNo));
    Persist();
    return &a.cards.back();
}

void Bank::BlockCard(Card& c) { c.blocked = true; Persist(); }
void Bank::UnblockCard(Card& c) { c.blocked = false; Persist(); }

bool Bank::CardPurchase(Account& a, Card& c, double amt, const std::string& merchant,
                        std::string& err)
{
    if (amt <= 0) { err = "amount must be positive"; return false; }
    if (c.blocked) { err = "card blocked"; return false; }
    if (a.status != AccStatus::ACTIVE) { err = "account not active"; return false; }

    if (c.type == CardType::DEBIT)
    {
        if (!a.debit(amt, TxnType::CARD_PAYMENT, "POS " + merchant))
        { err = "insufficient funds"; return false; }
    }
    else
    {
        if (c.outstanding + amt > c.limit) { err = "credit limit exceeded"; return false; }
        c.outstanding += amt;
        a.post(TxnType::CARD_PAYMENT, amt, "CC " + merchant);
    }
    Audit("customer", "card spend " + std::to_string((long long)amt) + " at " + merchant);
    Persist();
    return true;
}

bool Bank::PayCreditBill(Account& a, double amt, std::string& err)
{
    Card* c = a.creditCard();
    if (!c) { err = "no credit card"; return false; }
    if (amt <= 0 || amt > c->outstanding) { err = "amount invalid"; return false; }
    if (!a.debit(amt, TxnType::CARD_PAYMENT, "credit card bill"))
    { err = "insufficient funds"; return false; }
    c->outstanding -= amt;
    if (c->outstanding < 0.005) c->outstanding = 0.0;
    Audit("customer", "credit bill paid " + std::to_string((long long)amt));
    Persist();
    return true;
}

bool Bank::ApproveKyc(Account& a)
{
    a.status = AccStatus::ACTIVE;
    a.kycDue = addDays(nowDate(), 365);
    a.dormantOn.clear();
    Audit("admin", "KYC approved " + std::to_string(a.accNo));
    Persist();
    return true;
}

bool Bank::Freeze(Account& a, bool on)
{
    if (on)
    {
        if (a.status != AccStatus::ACTIVE) return false;
        a.status = AccStatus::FROZEN;
    }
    else
    {
        if (a.status != AccStatus::FROZEN) return false;
        a.status = AccStatus::ACTIVE;
        a.kycDue = addDays(nowDate(), 365);
    }
    Audit("admin", std::string(on ? "frozen " : "unfrozen ") + std::to_string(a.accNo));
    Persist();
    return true;
}

bool Bank::CloseRequest(Account& a)
{
    if (a.status == AccStatus::CLOSED_PENDING) return false;
    a.status = AccStatus::CLOSED_PENDING;
    a.closeReq = nowDate();
    Audit("admin", "close requested " + std::to_string(a.accNo));
    Persist();
    return true;
}

bool Bank::FinalDelete(Account& a)
{
    if (a.status != AccStatus::CLOSED_PENDING) return false;
    if (daysBetween(a.closeReq, nowDate()) < 30) return false;
    long long no = a.accNo;
    m_accs.erase(std::remove_if(m_accs.begin(), m_accs.end(),
        [no](const std::unique_ptr<Account>& p) { return p->accNo == no; }),
        m_accs.end());
    Audit("admin", "account purged " + std::to_string(no));
    Persist();
    return true;
}

bool Bank::Revive(Account& a, const std::string& mobile, const std::string& email)
{
    if (a.status != AccStatus::DORMANT && a.status != AccStatus::FROZEN &&
        a.status != AccStatus::CLOSED_PENDING) return false;
    if (!valid::mobile(mobile) || !valid::email(email)) return false;
    a.mobile = mobile;
    a.email = email;
    a.status = AccStatus::ACTIVE;
    a.dormantOn.clear();
    a.closeReq.clear();
    a.lastActive = nowDate();
    a.kycDue = addDays(nowDate(), 365);
    Audit("admin", "account revived " + std::to_string(a.accNo));
    Persist();
    return true;
}

bool Bank::SetNominee(Account& a, const std::string& name, const std::string& rel,
                      const std::string& mobile, std::string& err)
{
    if (!valid::mobile(mobile)) { err = "nominee mobile invalid"; return false; }
    a.nomineeName = name;
    a.nomineeRel = rel;
    a.nomineeMobile = mobile;
    Audit("admin", "nominee set on " + std::to_string(a.accNo));
    Persist();
    return true;
}

bool Bank::AddBeneficiary(Account& a, long long target, const std::string& label,
                          std::string& err)
{
    if (target == a.accNo) { err = "cannot add self"; return false; }
    if (!Find(target)) { err = "account not found"; return false; }
    for (auto& b : a.benes) if (b.accNo == target) { err = "already added"; return false; }
    a.benes.push_back({ target, label, false, 0.0, 1 });
    Persist();
    return true;
}

bool Bank::RemoveBeneficiary(Account& a, long long target)
{
    size_t before = a.benes.size();
    a.benes.erase(std::remove_if(a.benes.begin(), a.benes.end(),
        [target](const Beneficiary& b) { return b.accNo == target; }), a.benes.end());
    Persist();
    return a.benes.size() != before;
}

void Bank::RunInterest()
{
    for (auto& a : m_accs)
    {
        if (a->status != AccStatus::ACTIVE) continue;
        double r = a->interestRate();
        if (r <= 0) continue;
        double amt = a->balance * r / 12.0;
        if (amt > 0.01) a->credit(amt, TxnType::INTEREST, "monthly interest");
    }
    Audit("admin", "interest run");
    Persist();
}

void Bank::RunMonthlyFee()
{
    for (auto& a : m_accs)
    {
        if (a->status != AccStatus::ACTIVE) continue;
        if (a->balance >= a->minBalance()) continue;
        double fee = 150.0;
        if (a->balance >= fee) a->debit(fee, TxnType::FEE, "below min balance fee");
    }
    Audit("admin", "monthly fee run");
    Persist();
}

void Bank::RunStanding()
{
    int today = std::stoi(nowDate().substr(8, 2));
    for (auto& a : m_accs)
    {
        if (a->status != AccStatus::ACTIVE) continue;
        for (auto& b : a->benes)
        {
            if (!b.standing || b.day != today || b.amount <= 0) continue;
            std::string err;
            if (Transfer(*a, b.accNo, b.amount, err))
                Audit("system", "standing instruction to " + std::to_string(b.accNo));
        }
    }
    Persist();
}

void Bank::Refresh(Account& a)
{
    if (a.status != AccStatus::ACTIVE) return;
    if (!a.kycDue.empty() && daysBetween(a.kycDue, nowDate()) > 0)
    {
        a.status = AccStatus::FROZEN;
        Audit("system", "auto freeze KYC overdue " + std::to_string(a.accNo));
    }
    else if (!a.lastActive.empty() && daysBetween(a.lastActive, nowDate()) > 180)
    {
        a.status = AccStatus::DORMANT;
        a.dormantOn = nowDate();
        Audit("system", "auto dormant " + std::to_string(a.accNo));
    }
}

void Bank::Sweep()
{
    for (auto& a : m_accs) Refresh(*a);
    Persist();
}

std::string Bank::Statement(Account& a, const std::string& from, const std::string& to)
{
    std::string path = "data\\statements\\" + std::to_string(a.accNo) + "_" +
                       nowStamp().substr(0, 10) + ".txt";
    std::ofstream out(path);
    out << "LOCAL BANK - STATEMENT\nA/C " << a.accNo << "  " << a.name
        << "\nPERIOD " << from << " to " << to << "\n\n";
    for (const auto& t : a.ledger.all())
    {
        std::string d = t.ts.substr(0, 10);
        if (d < from || d > to) continue;
        out << t.ts << "  " << std::setw(12) << std::fixed << std::setprecision(2)
            << t.amount << "  bal " << t.balAfter << "  " << t.note << '\n';
    }
    out << "\nCLOSING BALANCE " << std::fixed << std::setprecision(2) << a.balance << '\n';
    return path;
}

std::string Bank::Certificate(Account& a)
{
    std::string path = "data\\certificates\\" + std::to_string(a.accNo) + "_" +
                       nowStamp().substr(0, 10) + ".txt";
    std::ofstream out(path);
    out << "LOCAL BANK - BALANCE CERTIFICATE\n"
        << "Date: " << nowDate() << "\n"
        << "Holder: " << a.name << "\n"
        << "Account: " << a.accNo << " (" << a.typeName() << ")\n"
        << "Balance: INR " << std::fixed << std::setprecision(2) << a.balance << "\n"
        << "Status: ACTIVE\n\nAuthorised signatory\n";
    Audit("system", "certificate issued " + std::to_string(a.accNo));
    return path;
}

}