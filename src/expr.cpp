// File: src/expr.cpp
#include "expr.hpp"
#include "util.hpp"
#include <cctype>
#include <sstream>
#include <vector>

namespace dgpp {

// Tokenizer
enum class TokKind { Num, Reg, Plus, Minus, Mul, Div, Mod, LParen, RParen, Deref, End, Bad };

struct Tok {
  TokKind k = TokKind::Bad;
  uint64_t num = 0;
  std::string text;
};

struct Lexer {
  std::string s;
  size_t i = 0;

  explicit Lexer(std::string in) : s(std::move(in)) {}

  void skipws() {
    while (i < s.size() && std::isspace((unsigned char)s[i])) i++;
  }

  Tok next() {
    skipws();
    if (i >= s.size()) return {TokKind::End, 0, ""};

    char c = s[i];

    if (c == '+') { i++; return {TokKind::Plus,0,"+"}; }
    if (c == '-') { i++; return {TokKind::Minus,0,"-"}; }
    if (c == '*') {
      i++;
      // unary deref is handled in parser; token is Mul (or Deref by context)
      return {TokKind::Mul,0,"*"};
    }
    if (c == '/') { i++; return {TokKind::Div,0,"/"}; }
    if (c == '%') { i++; return {TokKind::Mod,0,"%"}; }
    if (c == '(') { i++; return {TokKind::LParen,0,"("}; }
    if (c == ')') { i++; return {TokKind::RParen,0,")"}; }

    // register: $rax
    if (c == '$') {
      i++;
      size_t b = i;
      while (i < s.size() && (std::isalnum((unsigned char)s[i]) || s[i] == '_')) i++;
      if (i == b) return {TokKind::Bad,0,"$"};
      return {TokKind::Reg,0,s.substr(b, i-b)};
    }

    // number: hex or dec
    if (std::isdigit((unsigned char)c)) {
      size_t b = i;
      if (i + 1 < s.size() && s[i] == '0' && (s[i+1] == 'x' || s[i+1] == 'X')) {
        i += 2;
        while (i < s.size() && std::isxdigit((unsigned char)s[i])) i++;
      } else {
        while (i < s.size() && std::isdigit((unsigned char)s[i])) i++;
      }
      std::string tok = s.substr(b, i-b);
      uint64_t v = 0;
      if (!parse_u64(tok, v)) return {TokKind::Bad,0,tok};
      return {TokKind::Num,v,tok};
    }

    return {TokKind::Bad,0,std::string(1,c)};
  }
};

// Recursive descent parser with precedence.
// grammar:
// expr := term (('+'|'-') term)*
// term := factor (('*'|'/'|'%') factor)*
// factor := ('-' factor) | ('*' factor) | primary
// primary := number | reg | '(' expr ')'
struct Parser {
  Lexer lx;
  Tok cur;
  const user_regs_struct& regs;
  ExprEval::MemReadFn memread;
  void* mem_user;
  std::string err;

  Parser(const std::string& s, const user_regs_struct& r, ExprEval::MemReadFn mr, void* mu)
    : lx(s), regs(r), memread(mr), mem_user(mu) { cur = lx.next(); }

  void adv() { cur = lx.next(); }

  bool accept(TokKind k) {
    if (cur.k == k) { adv(); return true; }
    return false;
  }

  bool expect(TokKind k, const char* msg) {
    if (accept(k)) return true;
    err = msg;
    return false;
  }

  bool parse_expr(uint64_t& out) {
    if (!parse_term(out)) return false;
    while (cur.k == TokKind::Plus || cur.k == TokKind::Minus) {
      TokKind op = cur.k;
      adv();
      uint64_t rhs = 0;
      if (!parse_term(rhs)) return false;
      if (op == TokKind::Plus) out = out + rhs;
      else out = out - rhs;
    }
    return true;
  }

  bool parse_term(uint64_t& out) {
    if (!parse_factor(out)) return false;
    while (cur.k == TokKind::Mul || cur.k == TokKind::Div || cur.k == TokKind::Mod) {
      TokKind op = cur.k;
      adv();
      uint64_t rhs = 0;
      if (!parse_factor(rhs)) return false;
      if (op == TokKind::Mul) out = out * rhs;
      else if (op == TokKind::Div) {
        if (rhs == 0) { err = "division by zero"; return false; }
        out = out / rhs;
      } else {
        if (rhs == 0) { err = "mod by zero"; return false; }
        out = out % rhs;
      }
    }
    return true;
  }

  bool parse_factor(uint64_t& out) {
    // unary minus
    if (accept(TokKind::Minus)) {
      uint64_t v = 0;
      if (!parse_factor(v)) return false;
      out = (uint64_t)(0 - v);
      return true;
    }
    // unary deref: *(expr)
    if (cur.k == TokKind::Mul) {
      // Interpret as deref in unary position
      adv();
      uint64_t addr = 0;
      if (!parse_factor(addr)) return false;
      if (!memread) { err = "memory deref not supported"; return false; }
      out = memread(mem_user, addr);
      return true;
    }
    return parse_primary(out);
  }

  bool parse_primary(uint64_t& out) {
    if (cur.k == TokKind::Num) { out = cur.num; adv(); return true; }
    if (cur.k == TokKind::Reg) {
      uint64_t v = 0;
      if (!reg_lookup(regs, cur.text, v)) {
        err = "unknown register: $" + cur.text;
        return false;
      }
      out = v;
      adv();
      return true;
    }
    if (accept(TokKind::LParen)) {
      if (!parse_expr(out)) return false;
      if (!expect(TokKind::RParen, "expected ')'")) return false;
      return true;
    }
    err = "unexpected token: " + cur.text;
    return false;
  }
};

bool ExprEval::eval_u64(const std::string& expr,
                        const user_regs_struct& regs,
                        MemReadFn memread,
                        void* mem_user,
                        uint64_t& out,
                        std::string& err) {
  Parser p(expr, regs, memread, mem_user);
  if (!p.parse_expr(out)) { err = p.err; return false; }
  if (p.cur.k != TokKind::End) { err = "trailing input near: " + p.cur.text; return false; }
  return true;
}

bool reg_lookup(const user_regs_struct& r, const std::string& name, uint64_t& out) {
  // x86_64 GPRs + rip/rflags.
  if (name == "rax") { out = r.rax; return true; }
  if (name == "rbx") { out = r.rbx; return true; }
  if (name == "rcx") { out = r.rcx; return true; }
  if (name == "rdx") { out = r.rdx; return true; }
  if (name == "rsi") { out = r.rsi; return true; }
  if (name == "rdi") { out = r.rdi; return true; }
  if (name == "rbp") { out = r.rbp; return true; }
  if (name == "rsp") { out = r.rsp; return true; }
  if (name == "r8")  { out = r.r8; return true; }
  if (name == "r9")  { out = r.r9; return true; }
  if (name == "r10") { out = r.r10; return true; }
  if (name == "r11") { out = r.r11; return true; }
  if (name == "r12") { out = r.r12; return true; }
  if (name == "r13") { out = r.r13; return true; }
  if (name == "r14") { out = r.r14; return true; }
  if (name == "r15") { out = r.r15; return true; }
  if (name == "rip") { out = r.rip; return true; }
  if (name == "eflags" || name == "rflags") { out = r.eflags; return true; }
  return false;
}

} // namespace dgpp
