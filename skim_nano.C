// Makes a small copy of a NanoAOD file for the UserVsd-*.py scripts: keeps the
// first nKeep events that pass sel, with all their branches, and the small
// Runs, LuminosityBlocks and MetaData trees. ParameterSets (CMSSW
// configuration provenance) is left out.
//
// The UserVsd-*.py scripts use the first N_TARGET events with a valid
// B->J/psi Ks vertex, so with the default selection they produce the same
// VSD file from the small copy as from the full one, as long as
// N_TARGET <= nKeep.
//
//   mv data/BdToJpsiKShort.root data/BdToJpsiKShort-full.root
//   root -l -b -q 'skim_nano.C("data/BdToJpsiKShort-full.root", "data/BdToJpsiKShort.root", 500)'
//
// Without a selection, sel = "", the first nKeep events are kept.

void skim_nano(const char *in, const char *out, int nKeep = 500,
               const char *sel = "Sum$(bjpsiks_kin_valid)>0")
{
   auto fin = TFile::Open(in);
   if (!fin || fin->IsZombie())
      return;
   auto t = fin->Get<TTree>("Events");

   // the entry of the nKeep-th passing event bounds the scan
   t->SetEstimate(t->GetEntries() + 1);
   Long64_t n = t->Draw("Entry$", sel, "goff");
   if (n <= 0) {
      printf("skim_nano: no event passes '%s'\n", sel);
      return;
   }
   Long64_t last = t->GetV1()[std::min<Long64_t>(nKeep, n) - 1];

   // same compression as the input
   auto fout = TFile::Open(out, "RECREATE", "", fin->GetCompressionSettings());
   auto tout = t->CopyTree(sel, "", last + 1, 0);
   printf("Events: %lld of %lld kept (scanned entries 0-%lld)\n", tout->GetEntries(), t->GetEntries(), last);
   tout->Write();

   for (auto name : {"Runs", "LuminosityBlocks", "MetaData"}) {
      if (auto tt = fin->Get<TTree>(name)) {
         fout->cd();
         tt->CloneTree(-1, "fast")->Write();
      }
   }
   if (auto tag = fin->Get("tag")) {
      fout->cd();
      tag->Write("tag");
   }
   fout->Close();
}
