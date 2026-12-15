#ifndef FWTriggerFilter_h
#define FWTriggerFilter_h

// Event filter on the fired triggers (HLT paths, L1 seeds), used by EventManager.
//
// An expression is a list of patterns joined with || and &&, where && binds
// tighter, e.g. "HLT_Mu*_Jpsi* && L1_DoubleMu* || HLT_Dimuon0*". A pattern
// may use the wildcards * and ?, ignores case (as the GUI's suggestions do),
// and passes an event when it matches one of the event's fired triggers.
//
// Not part of the EventManager dictionary: STL members there would make ROOT
// look their types up with cling when the TClass of EventManager is created.

#include "FWProvider.h"

#include <fnmatch.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <unordered_map>
#include <vector>

class FWTriggerFilter
{
public:
   bool        m_enabled{false};
   std::string m_expr;
   std::string m_error; // why m_expr could not be parsed, empty when it is valid

   // Reads the fired triggers of all events.
   void Load(FWProvider *prov)
   {
      prov->LoadAllTriggers();
      m_names.clear();
      m_fired.clear();
      std::unordered_map<std::string, int> ids;
      std::vector<std::string> fired;
      Long64_t n = prov->GetNumEvents();
      m_fired.resize(n);
      for (Long64_t e = 0; e < n; ++e)
      {
         prov->GetFiredTriggers(e, fired);
         for (auto &name : fired)
         {
            auto it = ids.emplace(name, (int)m_names.size()).first;
            if (it->second == (int)m_names.size())
               m_names.push_back(name);
            m_fired[e].push_back(it->second);
         }
      }
      m_loaded = true;
   }

   // whether Load() has run
   bool Loaded() const { return m_loaded; }

   // all triggers fired in at least one event
   const std::vector<std::string> &Names() const { return m_names; }

   // Sets the expression and recomputes the passing events. If the expression
   // is invalid, m_error says why and no event passes.
   void SetExpression(const std::string &expr)
   {
      size_t first = expr.find_first_not_of(' '), last = expr.find_last_not_of(' ');
      m_expr = first == std::string::npos ? "" : expr.substr(first, last - first + 1);
      m_error.clear();
      m_passed.clear();
      std::vector<std::vector<std::string>> orTerms;
      if (m_expr.empty() || !Parse(m_expr, orTerms))
         return;

      // per pattern, which of m_names it matches
      std::vector<std::vector<std::vector<bool>>> matches;
      for (auto &term : orTerms)
      {
         matches.emplace_back();
         for (auto &pattern : term)
         {
            std::vector<bool> m(m_names.size());
            for (size_t i = 0; i < m_names.size(); ++i)
               m[i] = fnmatch(pattern.c_str(), m_names[i].c_str(), FNM_CASEFOLD) == 0;
            matches.back().push_back(std::move(m));
         }
      }

      for (Long64_t e = 0; e < (Long64_t)m_fired.size(); ++e)
      {
         bool pass = std::any_of(matches.begin(), matches.end(), [&](auto &term) {
            return std::all_of(term.begin(), term.end(), [&](auto &m) {
               return std::any_of(m_fired[e].begin(), m_fired[e].end(), [&](int id) { return m[id]; });
            });
         });
         if (pass)
            m_passed.push_back(e);
      }
   }

   // filter on, with a valid expression
   bool Active() const { return m_enabled && !m_expr.empty() && m_error.empty(); }

   Long64_t NumPassed() const { return m_passed.size(); }

   bool Passes(Long64_t e) const { return std::binary_search(m_passed.begin(), m_passed.end(), e); }

   // Place of event e among the passing events, from 1; 0 if e does not pass.
   Long64_t Position(Long64_t e) const
   {
      auto it = std::lower_bound(m_passed.begin(), m_passed.end(), e);
      return it != m_passed.end() && *it == e ? it - m_passed.begin() + 1 : 0;
   }

   // The passing event closest to e, the later one on a tie; -1 if none passes.
   Long64_t Nearest(Long64_t e) const
   {
      if (m_passed.empty())
         return -1;
      auto it = std::lower_bound(m_passed.begin(), m_passed.end(), e);
      if (it == m_passed.end())
         return m_passed.back();
      if (it == m_passed.begin() || *it - e <= e - *(it - 1))
         return *it;
      return *(it - 1);
   }

   // The next / previous passing event after / before e, wrapping around; -1 if none passes.
   Long64_t Next(Long64_t e) const
   {
      if (m_passed.empty())
         return -1;
      auto it = std::upper_bound(m_passed.begin(), m_passed.end(), e);
      return it == m_passed.end() ? m_passed.front() : *it;
   }

   Long64_t Previous(Long64_t e) const
   {
      if (m_passed.empty())
         return -1;
      auto it = std::lower_bound(m_passed.begin(), m_passed.end(), e);
      return it == m_passed.begin() ? m_passed.back() : *(it - 1);
   }

private:
   std::vector<std::string>      m_names;  // trigger names, indexed by id
   std::vector<std::vector<int>> m_fired;  // per event, ids of the fired triggers
   std::vector<Long64_t>         m_passed; // passing events, sorted
   bool                          m_loaded{false};

   static bool IsPatternChar(char c) { return std::isalnum((unsigned char)c) || c == '_' || c == '*' || c == '?'; }

   // Splits a non-empty expr into || terms of && patterns; sets m_error on failure.
   bool Parse(const std::string &expr, std::vector<std::vector<std::string>> &orTerms)
   {
      orTerms.assign(1, {});
      bool wantPattern = true;
      size_t i = 0;
      while (i < expr.size())
      {
         char c = expr[i];
         if (c == ' ')
         {
            ++i;
         }
         else if (IsPatternChar(c))
         {
            if (!wantPattern)
               return Fail("missing || or && before '" + expr.substr(i) + "'");
            size_t j = i;
            while (j < expr.size() && IsPatternChar(expr[j]))
               ++j;
            orTerms.back().push_back(expr.substr(i, j - i));
            wantPattern = false;
            i = j;
         }
         else if ((c == '|' || c == '&') && i + 1 < expr.size() && expr[i + 1] == c)
         {
            if (wantPattern)
               return Fail(std::string("missing trigger name before ") + c + c);
            if (c == '|')
               orTerms.emplace_back();
            wantPattern = true;
            i += 2;
         }
         else
         {
            return Fail(std::string("unexpected '") + c + "'");
         }
      }
      if (wantPattern)
         return Fail("missing trigger name at the end");
      return true;
   }

   bool Fail(const std::string &error)
   {
      m_error = error;
      return false;
   }
};

#endif
