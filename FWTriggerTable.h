#ifndef FWTriggerTable_h
#define FWTriggerTable_h

#include "FWProvider.h"

#include <ROOT/REveElement.hxx>

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

// Names of the triggers that fired in the current event, as the provider
// reports them (FWProvider::GetFiredTriggers), e.g. HLT_PFJet40 or
// L1_SingleJet60. Trigger bits are not a collection: there are no items to
// draw or select, only names. The TriggerTable view (ui5/view/TriggerTable.view.xml)
// shows this element; its viewer has the view type "TriggerTable".
class FWTriggerTable : public ROOT::Experimental::REveElement
{
   FWProvider *m_provider{nullptr};
   std::vector<std::string> m_fired;

public:
   FWTriggerTable(FWProvider *p) : REveElement("Triggers"), m_provider(p) {}

   // Reads the fired triggers of the provider's current event; called by
   // EventManager::GotoEvent().
   void Update()
   {
      m_provider->GetFiredTriggers(m_provider->GetEventIdx(), m_fired);
      StampObjProps();
   }

   Int_t WriteCoreJson(nlohmann::json &j, Int_t rnr_offset) override
   {
      Int_t ret = REveElement::WriteCoreJson(j, rnr_offset);
      j["fFired"] = m_fired;
      return ret;
   }
};

#endif
