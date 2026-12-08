#ifndef VsdProvider_h
#define VsdProvider_h
#include "VsdBase.h"
#include "FWProvider.h"
#include "TClass.h"
#include "TFile.h"
#include "TVirtualCollectionProxy.h"
#include "TBranchElement.h"
#include "TPRegexp.h"
#include <iostream>
#include "nlohmann/json.hpp"
#include <ROOT/REveTableInfo.hxx>


inline VsdProvider *g_provider = nullptr;

struct ColBranchInfo
{
    TBranchElement *m_branch;
    TClass *m_cclass, *m_eclass;
    TVirtualCollectionProxy *m_proxy;
    long long m_base_offset;
    char *m_collection;
    std::string m_name;

    VsdBase *vsd_base_at(int i)
    {
        return (VsdBase *)((void *)((long long)m_proxy->At(i) + m_base_offset));
    }

    ColBranchInfo(TBranchElement *i_branch, TClass *i_cclass, TClass* i_eclass, TVirtualCollectionProxy *i_proxy,
    long long i_base_offset, char *i_collection, std::string i_name) : m_branch(i_branch), m_eclass(i_eclass),
    m_proxy(i_proxy), m_base_offset(i_base_offset), m_collection(i_collection), m_name(i_name) {}

    ColBranchInfo() = default;
};

class VsdProvider : public FWProvider
{
public:
    TTree *m_vsdTree{nullptr};
    VsdEventInfo m_eventInfo;

    Long64_t m_eventIdx{0};
    std::vector<VsdCollection *> m_collections;
    std::string m_title{"VsdProvider"};

    // New!
    std::map<std::string, ColBranchInfo> cmap;
    TClass *vsdbase_class = TClass::GetClass<VsdBase>();

    // "Triggers" branch, vector<string> with the names of the fired triggers
    TBranchElement *m_triggerBranch{nullptr};

    nlohmann::json *m_config{nullptr}; // used by NanoProvider (bootstrap.C)

    virtual ~VsdProvider() {}

    VsdProvider() {} // default ctor for NanoProvider (no VSD TTree)

    // construcutor
    VsdProvider(std::string fn)
    {
        m_title = fn;

        TFile *f = TFile::Open(fn.c_str(), "READ");
        TTree *tree = (TTree *)f->Get("VSD");
        printf("\n--- Starting branch processing ...\n");

        TPMERegexp re("^(?:std::)?vector<(Vsd[\\w\\d]+)>$");
        int i = 0;
        TIter bi(tree->GetListOfBranches());
        while (TBranch *br = (TBranch *)bi())
        {
            TBranchElement *bre = dynamic_cast<TBranchElement *>(br);
            printf("  %2d. name='%s' class='%s' ptr=%p mother_ptr=%p branch_class='%s' branch_element_ptr=%p\n",
                   ++i, br->GetName(), br->GetClassName(), br, br->GetMother(), br->ClassName(), bre);

            if (bre && std::string(br->GetName()) == "Triggers")
            {
                m_triggerBranch = bre;
                continue;
            }

            if (bre && re.Match(br->GetClassName()))
            {
                printf("      matched type '%s' ... whole = '%s'\n",
                       re[1].Data(), re[0].Data());

                bre->GetEntry(0);
                // printf(" get entry(0) -> address=%p object=%p -- VsdBase offset=%d\n",
                //       bre->GetAddress(), bre->GetObject());

                TClass *cc = TClass::GetClass(br->GetClassName());
                TVirtualCollectionProxy *cp = cc->GetCollectionProxy()->Generate();
                cp->PushProxy(bre->GetObject());

                TClass *ec = TClass::GetClass(re[1].Data());
                void *ooo = ec->New();
                long long off = ec->GetBaseClassOffset(vsdbase_class, ooo);
                ec->Destructor(ooo);

                ColBranchInfo brInfo(bre, cc, ec, cp, off, bre->GetObject(), br->GetName());
                cmap.insert({br->GetName(), brInfo});

                printf("  post get entry 0 %s %u\n",
                       br->GetName(), cp->Size());

                std::string colType = re[1].Data();
                VsdCollection* vc = new VsdCollection(br->GetName(), colType.substr(3));
                addCollection(vc);
                try
                {
                    nlohmann::json data = nlohmann::json::parse(br->GetTitle());
                    // std::cout << data.dump(3) << "\n";
                    for (auto &el : data.items())
                    {
                        // std::cout << "key: " << el.key() << ", value:" << el.value() << '\n';
                        if (el.key() == "filter") {
                            vc->m_filter = el.value();
                        }
                        if (el.key() == "color") {
                            vc->m_color = el.value();
                        }
                        if (el.key() == "purpose") {
                            vc->m_purpose = el.value();
                        }
                        if (el.key() == "var") {
                            vc->m_varConfig = el.value().dump();
                        }
                    }
                }
                catch (nlohmann::json::parse_error &ex)
                {
                    std::cerr << "parse error  "<< br->GetTitle() << " at byte " << ex.byte << std::endl;
                }
            }
        }

        m_vsdTree = tree; // Old
    }

    void addCollection(VsdCollection *h)
    {
        m_collections.push_back(h);

        if (h->m_purpose == "Jet")
            h->m_color = kYellow;
        if (h->m_purpose == "MET")
            h->m_color = kRed;
        if (h->m_purpose == "Muon")
            h->m_color = kRed;
        if (h->m_purpose == "Vertex")
            h->m_color = kBlack;
        if (h->m_purpose == "Candidate")
            h->m_color = kGreen;
    }

    virtual void set_event_info()
    {
        // printf("vsd provider %lld events total %lld !!!!! \n", m_eventIdx, GetNumEvents());
        m_eventInfo = VsdEventInfo(9999, 9999, m_eventIdx);

        for (auto &vsdc : m_collections)
        {
            if (vsdc->m_purpose == "EventInfo")
            {
                if (vsdc->m_list.empty())
                {
                    printf("empty event info !\n");
                    return;
                }
                VsdEventInfo *ei = dynamic_cast<VsdEventInfo *>(vsdc->m_list[0]);
                m_eventInfo = *ei;
                // printf("...... setting event info %lld \n", m_eventInfo.event());
                return;
            }
        }

        // just set event id if other information is not available
        m_eventInfo = VsdEventInfo(9999, 9999, m_eventIdx);
    }

    VsdCollection *RefColl(const std::string &name)
    {
        for (auto collection : m_collections)
        {
            if (name == collection->m_name)
                return collection;
        }
        return nullptr;
    }

    void GotoEvent(int eventIdx) override
    {
        m_eventIdx = eventIdx;

        if (!cmap.empty())
        {
            // VSD TTree path: branches are vector<VsdXxx> read via cmap
            m_vsdTree->GetEntry(eventIdx);
            for (auto &&[name, cbi] : cmap)
            {
                cbi.m_branch->GetEntry(eventIdx);
                VsdCollection *vc = RefColl(name);
                vc->m_list.clear();
                int ss = cbi.m_proxy->Size();
                for (int i = 0; i < ss; ++i)
                    vc->m_list.push_back(cbi.vsd_base_at(i));
            }
        }
        else
        {
            // NanoAOD path: caller already called GetEntry; each collection
            // has a fill() that reads directly from VSDReader members.
            for (auto coll : m_collections)
            {
                coll->m_list.clear();
                coll->fill();
            }
        }
        set_event_info();
    }

    Long64_t GetNumEvents() override { return m_vsdTree->GetEntriesFast(); }

    //--------------------------------------------------------------------------
    // FWProvider

    const std::string &GetTitle() const override { return m_title; }

    Long64_t GetEventIdx() const override { return m_eventIdx; }

    FWEventId GetEventId() override
    {
        return FWEventId{m_eventInfo.run(), m_eventInfo.lumi(), m_eventInfo.event()};
    }

    std::vector<FWCollectionSpec> GetCollectionSpecs() override
    {
        std::vector<FWCollectionSpec> specs;
        for (auto vsdc : m_collections)
        {
            if (vsdc->m_purpose == "EventInfo")
                continue;

            FWCollectionSpec s;
            s.m_name = vsdc->m_name;
            s.m_itemClass = "Vsd" + vsdc->m_type; // !!! This works beacuse it is a root macro
            if (!TClass::GetClass(s.m_itemClass.c_str()))
                s.m_itemClass = vsdc->m_purpose;
            s.m_proxyBuilder = vsdc->m_purpose + "ProxyBuilder";
            s.m_color = vsdc->m_color;
            s.m_filter = vsdc->m_filter;
            s.m_varConfig = vsdc->m_varConfig;
            specs.push_back(s);
        }
        return specs;
    }

    void GetItems(const std::string &collection, std::vector<void *> &items) override
    {
        for (auto vsd : RefColl(collection)->m_list)
            items.push_back(vsd);
    }

    bool HasTriggers() override { return m_triggerBranch != nullptr; }

    void GetFiredTriggers(Long64_t eventIdx, std::vector<std::string> &names) override
    {
        names.clear();
        if (!m_triggerBranch)
            return;
        // reads only this branch: the collections stay at the current event
        m_triggerBranch->GetEntry(eventIdx);
        if (auto fired = (std::vector<std::string> *)m_triggerBranch->GetObject())
            names = *fired;
    }

    void SetupTables(ROOT::Experimental::REveTableViewInfo *tableInfo) override
    {
        tableInfo->table("VsdVertex").
            column("x",  1, "i.x()").
            column("y",  1, "i.y()").
            column("z",  1, "i.z()");

        tableInfo->table("VsdCandidate").
            column("pt",  1, "i.pt()").
            column("eta", 3, "i.eta()").
            column("phi", 3, "i.phi()").
            column("charge", 3, "i.charge()").
            column("pdgId", 0, "i.pdgId()");

        tableInfo->table("VsdElectron").
            column("pt",  1, "i.pt()").
            column("eta", 3, "i.eta()").
            column("phi", 3, "i.phi()").
            column("HoE", 3, "i.hadronicOverEm()");

        tableInfo->table("VsdMET").
            column("pt",  1, "i.pt()").
            column("sumEt", 3, "i.sumEt()").
            column("phi", 3, "i.phi()");

        tableInfo->table("VsdJet").
            column("pt",  1, "i.pt()").
            column("eta", 3, "i.eta()").
            column("phi", 3, "i.phi()").
            column("hadFraction", 3, "i.hadFraction()");
    }
};

#endif // VsdProvider_h
