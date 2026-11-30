#pragma once
#include <string>
#include <vector>
#include <memory>
#include <ctime>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <iostream>
#include <iomanip>
#include <random>
#include <stdexcept>
#include <cstdint>

namespace bank {

enum class AccType   { SAVINGS, CURRENT };
enum class AccStatus { PENDING_KYC, ACTIVE, DORMANT, FROZEN, CLOSED_PENDING, CLOSED };
enum class TxnType   { DEPOSIT, WITHDRAW, TRANSFER_IN, TRANSFER_OUT,
                       CHEQUE_DEPOSIT, CARD_PAYMENT, FEE, INTEREST };
enum class CardType  { DEBIT, CREDIT };

std::string nowDate();
std::string nowStamp();
std::string addDays(const std::string& date, int days);
int         daysBetween(const std::string& a, const std::string& b);
std::string hashSecret(const std::string& value);
std::string makeSalt();
std::string hashSalted(const std::string& salt, const std::string& value);
bool        strongPassword(const std::string& s);

template <typename T>
class Registry
{
    std::vector<T> items;
public:
    void add(const T& t) { items.push_back(t); }
    void clear() { items.clear(); }
    size_t size() const { return items.size(); }
    std::vector<T>& all() { return items; }
    const std::vector<T>& all() const { return items; }

    template <typename P>
    std::vector<T> where(P pred) const
    {
        std::vector<T> out;
        for (const auto& i : items) if (pred(i)) out.push_back(i);
        return out;
    }
};

struct Transaction
{
    long long   id = 0;
    std::string ts;
    TxnType     type = TxnType::DEPOSIT;
    double      amount = 0.0;
    double      balAfter = 0.0;
    std::string note;
};

struct ChequeBook
{
    long long   id = 0;
    std::string bookNo;
    int         leaves = 0;
    int         used = 0;
    std::string issuedOn;
    bool        blocked = false;
};

struct Cheque
{
    long long   id = 0;
    double      amount = 0.0;
    std::string payee;
    std::string status = "ISSUED";   // ISSUED | PENDING | CLEARED | BOUNCED | STOPPED
    std::string issuedOn;
    std::string hash;
    std::string bookNo;
    int         leafNo = 0;
};

struct Card
{
    std::string number;
    std::string pinH;
    CardType    type = CardType::DEBIT;
    bool        blocked = false;
    std::string issuedOn;
    double      limit = 0.0;
    double      outstanding = 0.0;
};

struct Beneficiary
{
    long long   accNo = 0;
    std::string name;
    bool        standing = false;
    double      amount = 0.0;
    int         day = 1;
};

class Account
{
public:
    long long   accNo = 0;
    std::string name, mobile, email, address, photo;
    std::string aadhaarH, panH, pinH;
    std::string nomineeName, nomineeRel, nomineeMobile;
    AccType     type = AccType::SAVINGS;
    AccStatus   status = AccStatus::PENDING_KYC;
    double      balance = 0.0;
    std::string openedOn, kycDue, lastActive, closeReq, dormantOn;

    Registry<Transaction> ledger;
    std::vector<Cheque>      cheques;
    std::vector<Card>        cards;
    std::vector<ChequeBook>  books;
    std::vector<Beneficiary> benes;

    virtual ~Account() = default;
    virtual double      interestRate() const { return 0.035; }
    virtual std::string typeName() const { return "SAVINGS"; }
    virtual double      minBalance() const { return 500.0; }

    void post(TxnType t, double amt, const std::string& note);
    bool debit(double amt, TxnType t, const std::string& note);
    void credit(double amt, TxnType t, const std::string& note);

    Card* debitCard();
    Card* creditCard();
    int   freeLeaves() const;

    std::string serialize() const;
    static std::unique_ptr<Account> deserialize(const std::string& line);
};

class SavingsAccount : public Account
{
public:
    SavingsAccount() { type = AccType::SAVINGS; }
    double interestRate() const override { return 0.035; }
    std::string typeName() const override { return "SAVINGS"; }
    double minBalance() const override { return 500.0; }
};

class CurrentAccount : public Account
{
public:
    CurrentAccount() { type = AccType::CURRENT; }
    double interestRate() const override { return 0.0; }
    std::string typeName() const override { return "CURRENT"; }
    double minBalance() const override { return 0.0; }
};

class Bank
{
public:
    void Init();
    void Persist();
    void Audit(const std::string& actor, const std::string& action);

    Account* Find(long long accNo);
    Account* FindByCard(const std::string& cardNo);
    std::vector<Account*> All();
    std::vector<Account*> Search(const std::string& needle);

    bool AdminCheck(const std::string& pass);
    bool AdminSetPass(const std::string& pass, std::string& err);
    void ResetAdmin();

    long long Open(const std::string& name, const std::string& mobile,
                   const std::string& email, const std::string& address,
                   const std::string& aadhaar, const std::string& pan,
                   const std::string& photo, AccType type, double opening,
                   const std::string& pin);

    bool Deposit(Account& a, double amt, const std::string& note, bool cheque);
    bool Withdraw(Account& a, double amt, const std::string& note, std::string& err);
    bool Transfer(Account& from, long long toNo, double amt, std::string& err);

    long long IssueChequeBook(Account& a, int leaves, std::string& err);
    long long IssueCheque(Account& a, double amt, const std::string& payee, std::string& err);
    bool StopCheque(long long chequeId, std::string& err);
    bool VerifyCheque(long long chequeId, bool clear, std::string& err);

    Card* IssueCard(Account& a, CardType t, const std::string& pin, std::string& err);
    void  BlockCard(Card& c);
    void  UnblockCard(Card& c);
    bool  CardPurchase(Account& a, Card& c, double amt, const std::string& merchant,
                       std::string& err);
    bool  PayCreditBill(Account& a, double amt, std::string& err);

    bool ApproveKyc(Account& a);
    bool Freeze(Account& a, bool on);
    bool CloseRequest(Account& a);
    bool FinalDelete(Account& a);
    bool Revive(Account& a, const std::string& mobile, const std::string& email);

    bool SetNominee(Account& a, const std::string& name, const std::string& rel,
                    const std::string& mobile, std::string& err);
    bool AddBeneficiary(Account& a, long long target, const std::string& label,
                        std::string& err);
    bool RemoveBeneficiary(Account& a, long long target);

    void RunInterest();
    void RunMonthlyFee();
    void RunStanding();
    void Sweep();
    void Refresh(Account& a);
    double WithdrawnToday(Account& a);

    std::string Statement(Account& a, const std::string& from, const std::string& to);
    std::string Certificate(Account& a);

private:
    void LoadAdmin();
    void SaveAdmin();

    std::vector<std::unique_ptr<Account>> m_accs;
    std::string m_adminSalt;
    std::string m_adminH;
    long long   m_chqSeq = 1;
    long long   m_bookSeq = 1;
};

namespace valid {
bool aadhaar(const std::string& s);
bool pan(const std::string& s);
bool mobile(const std::string& s);
bool email(const std::string& s);
bool luhn(const std::string& s);
}

}