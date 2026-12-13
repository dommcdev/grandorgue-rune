/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

/*
 * A C++ port of the Hauptwerk to GrandOrgue ODF converter of OdfEdit by Eric
 * Turpault (https://github.com/GrandOrgue/OdfEdit, class C_ODF_HW2GO). This
 * file contains the building of the stops, of the ranks and their pipes, of
 * the windchest groups and of the enclosures.
 */

#include <algorithm>
#include <cmath>

#include "GOHauptwerkConverter.h"

namespace {

std::string zfill3(int value) {
  char buf[16];

  snprintf(buf, sizeof(buf), "%03d", value);
  return buf;
}

std::string last3(const std::string &uid) {
  return uid.size() >= 3 ? uid.substr(uid.size() - 3) : uid;
}

const std::string WX_DUMMY = "DUMMY";

} // namespace

std::optional<GOHauptwerkGoSection> GOHauptwerkConverter::
  BuildStopNoisesAttributes(
    const std::vector<GOHWObject *> &mpAttackPipes,
    const std::vector<GOHWObject *> &mpReleasePipes) {
  std::optional<GOHauptwerkGoSection> res;
  GOHWObject *pFirstPipe = nullptr;

  for (GOHWObject *pPipe : mpAttackPipes)
    if (!pFirstPipe && pPipe)
      pFirstPipe = pPipe;

  if (pFirstPipe) {
    // the windchest group of the first pipe is used for all the pipes
    GOHWObject *pLayer
      = m_hw.GetFirstLinked(pFirstPipe, "Pipe_SoundEngine01_Layer");
    const std::string windchestUid = BuildWindchestGroup(
      m_hw.GetObjectByRef(
        "WindCompartment", pFirstPipe, "WindSupply_SourceWindCompartmentID"),
      m_hw.GetObjectByRef(
        "ContinuousControl", pLayer, "AmpLvl_ScalingContinuousControlID"),
      nullptr);
    GOHauptwerkGoSection &stop = res.emplace();
    const unsigned nPipes = mpAttackPipes.size();

    stop.SetInt("FirstAccessiblePipeLogicalKeyNumber", 1);
    stop.SetInt("FirstAccessiblePipeLogicalPipeNumber", 1);
    stop.SetInt("NumberOfAccessiblePipes", nPipes);
    stop.SetInt("NumberOfLogicalPipes", nPipes);
    stop.Set("WindchestGroup", last3(windchestUid));
    stop.Set("AcceptsRetuning", "N");
    if (mpReleasePipes.empty())
      stop.Set("Percussive", "N");
    else {
      // independent release samples
      stop.Set("Percussive", "Y");
      stop.Set("HasIndependentRelease", "Y");
    }

    for (unsigned pipeI = 0; pipeI < nPipes; pipeI++) {
      const std::string pipeId = "Pipe" + zfill3(pipeI + 1);
      GOHWObject *pAttackLayer
        = m_hw.GetFirstLinked(mpAttackPipes[pipeI], "Pipe_SoundEngine01_Layer");
      std::vector<std::string> attackFiles;

      if (pAttackLayer) {
        GOHWObject *pReleaseLayer = pipeI < mpReleasePipes.size()
          ? m_hw.GetFirstLinked(
              mpReleasePipes[pipeI], "Pipe_SoundEngine01_Layer")
          : nullptr;
        const std::vector<GOHWObject *> mpAttackSamples
          = m_hw.GetLinked(pAttackLayer, "Pipe_SoundEngine01_AttackSample");
        const std::vector<GOHWObject *> mpReleaseOfAttack
          = m_hw.GetLinked(pAttackLayer, "Pipe_SoundEngine01_ReleaseSample");
        const std::vector<GOHWObject *> mpAttackOfRelease
          = m_hw.GetLinked(pReleaseLayer, "Pipe_SoundEngine01_AttackSample");
        const std::vector<GOHWObject *> mpReleaseOfRelease
          = m_hw.GetLinked(pReleaseLayer, "Pipe_SoundEngine01_ReleaseSample");
        const std::vector<GOHWObject *> &mpReleaseSamples
          = !mpReleaseOfRelease.empty() ? mpReleaseOfRelease
          : !mpAttackOfRelease.empty()  ? mpAttackOfRelease
                                        : mpReleaseOfAttack;
        const double gain
          = GOHWObject::getFloat(pAttackLayer, "AmpLvl_LevelAdjustDecibels", 0);

        if (gain != 0)
          // some sample sets have -18 dB making the noise inaudible
          stop.SetFloat(pipeId + "Gain", std::max(gain, -5.0));

        for (GOHWObject *pAttackSample : mpAttackSamples) {
          GOHWObject *pSample = m_hw.GetFirstLinked(pAttackSample, "Sample");

          if (pSample) {
            const std::optional<std::string> file = ConvertFileName(
              GOHWObject::findAttr(pSample, "SampleFilename"),
              GOHWObject::getInt(pSample, "InstallationPackageID"));

            if (file)
              attackFiles.push_back(*file);
          }
        }
        if (!attackFiles.empty()) {
          stop.Set(pipeId, attackFiles[0]);
          if (attackFiles.size() > 1) {
            stop.SetInt(pipeId + "AttackCount", attackFiles.size() - 1);
            for (unsigned n = attackFiles.size(), i = 1; i < n; i++)
              stop.Set(pipeId + "Attack" + zfill3(i), attackFiles[i]);
          }
          if (!mpReleaseSamples.empty()) {
            int nReleases = 0;

            stop.Set(pipeId + "LoadRelease", "N");
            for (GOHWObject *pReleaseSample : mpReleaseSamples) {
              GOHWObject *pSample
                = m_hw.GetFirstLinked(pReleaseSample, "Sample");
              const std::optional<std::string> file = pSample
                ? ConvertFileName(
                    GOHWObject::findAttr(pSample, "SampleFilename"),
                    GOHWObject::getInt(pSample, "InstallationPackageID"))
                : std::nullopt;

              if (file)
                stop.Set(pipeId + "Release" + zfill3(++nReleases), *file);
            }
            stop.SetInt(pipeId + "ReleaseCount", nReleases);
          }
        }
      }
      if (attackFiles.empty())
        stop.Set(pipeId, WX_DUMMY);
    }
  }
  return res;
}

void GOHauptwerkConverter::AddStopRank(
  GOHauptwerkGoSection &ioStop,
  int &ioNRanks,
  const std::string &rankUid,
  const std::string &tremRankUid,
  int firstMappedInput,
  int nMappedInputs,
  int incrementToRank,
  int manualFirstMidiNote,
  int &ioFirstAccessKeyNb,
  int &ioLastAccessKeyNb) {
  const GOHauptwerkGoSection &rank = m_go[rankUid];
  const int rankFirstNote = rank.GetInt("FirstMidiNoteNumber");
  const int rankLastNote
    = rankFirstNote + rank.GetInt("NumberOfLogicalPipes") - 1;

  // 0 mapped division inputs: all the pipes of the rank
  if (nMappedInputs <= 0)
    nMappedInputs = rankLastNote - rankFirstNote + 1;

  // the range of the rank notes used by the division
  int rankFirstUsedNote = firstMappedInput + incrementToRank;

  if (rankFirstUsedNote < rankFirstNote) {
    firstMappedInput += rankFirstNote - rankFirstUsedNote;
    nMappedInputs -= rankFirstNote - rankFirstUsedNote;
    rankFirstUsedNote = rankFirstNote;
  }

  const int rankLastUsedNote
    = firstMappedInput + nMappedInputs - 1 + incrementToRank;

  if (rankLastUsedNote > rankLastNote)
    nMappedInputs -= rankLastUsedNote - rankLastNote;

  if (nMappedInputs > 0) {
    // the absolute number of the first manual key of the rank. It is made
    // relative to FirstAccessiblePipeLogicalKeyNumber once all the ranks are
    // added
    const int firstAccessKeyNb = firstMappedInput - manualFirstMidiNote + 1;
    const int firstPipeNb = rankFirstUsedNote - rankFirstNote + 1;

    for (const std::string &uid : {rankUid, tremRankUid})
      if (!uid.empty()) {
        const std::string prefix = "Rank" + zfill3(++ioNRanks);

        ioStop.Set(prefix, last3(uid));
        ioStop.SetInt(prefix + "FirstAccessibleKeyNumber", firstAccessKeyNb);
        ioStop.SetInt(prefix + "FirstPipeNumber", firstPipeNb);
        ioStop.SetInt(prefix + "PipeCount", nMappedInputs);
      }
    ioFirstAccessKeyNb = std::min(ioFirstAccessKeyNb, firstAccessKeyNb);
    ioLastAccessKeyNb
      = std::max(ioLastAccessKeyNb, firstAccessKeyNb + nMappedInputs - 1);
  }
}

std::string GOHauptwerkConverter::GetOrBuildStopRank(
  GOHWObject *pRank,
  GOHWObject *pAltRank,
  bool isSecondLayer,
  bool hasTremmedSamples,
  std::string &outTremRankUid) {
  const std::vector<GOHWObject *> mpPipes = m_hw.GetLinked(
    pRank, "Pipe_SoundEngine01", GOHauptwerkOdf::TO_CHILD, "ID");
  const std::vector<GOHWObject *> mpFirstLayers = mpPipes.empty()
    ? std::vector<GOHWObject *>()
    : m_hw.GetLinked(
        mpPipes[0], "Pipe_SoundEngine01_Layer", GOHauptwerkOdf::TO_CHILD, "ID");
  // the GO rank already built for the first layer of the first pipe
  std::string rankUid
    = mpFirstLayers.empty() ? std::string() : mpFirstLayers[0]->goUid;

  outTremRankUid.clear();
  if (!mpFirstLayers.empty()) {
    if (rankUid.empty()) {
      if (!hasTremmedSamples)
        rankUid = BuildRank(pRank);
      else if (!m_options.areTremmedSamplesSeparated)
        // the tremmed samples are added to the rank with IsTremulant=1
        rankUid = isSecondLayer ? BuildRank(pRank, 1, nullptr, 10)
                                : BuildRank(pRank, std::nullopt, pAltRank, 10);
      else {
        // the tremmed samples are placed in a separate rank
        rankUid = BuildRank(pRank, std::nullopt, nullptr, 0);
        outTremRankUid = isSecondLayer
          ? BuildRank(pRank, 1, nullptr, 1)
          : BuildRank(nullptr, std::nullopt, pAltRank, 1);
        if (!rankUid.empty())
          m_go[rankUid].tremRankUid = outTremRankUid;
      }
    } else if (m_options.areTremmedSamplesSeparated && m_go.count(rankUid))
      outTremRankUid = m_go[rankUid].tremRankUid;
  }
  if (!m_go.count(rankUid) || rankUid.rfind("Rank", 0) != 0)
    rankUid.clear();
  return rankUid;
}

std::optional<GOHauptwerkGoSection> GOHauptwerkConverter::
  BuildStopPipesAttributes(
    GOHWObject *pStop, const std::string &tremDefMethod) {
  std::optional<GOHauptwerkGoSection> res;
  GOHWObject *pDivision = m_hw.GetObjectByRef("Division", pStop, "DivisionID");
  const std::string manualUid = pDivision ? pDivision->goUid : std::string();

  if (!manualUid.empty() && m_go.count(manualUid)) {
    GOHauptwerkGoSection stop;
    const int manualFirstNote
      = m_go[manualUid].GetInt("FirstAccessibleKeyMIDINoteNumber");
    const bool hasTremmedSamples
      = m_options.isTremmedSamplesConverted && !tremDefMethod.empty();
    int nRanks = 0;
    int firstAccessKeyNb = 999;
    int lastAccessKeyNb = 0;

    stop.Set("Name", GOHWObject::getStr(pStop, "Name"));
    stop.manualUid = manualUid;
    pStop->goWindchestUids.clear();

    for (GOHWObject *pStopRank :
         m_hw.GetLinked(pStop, "StopRank", GOHauptwerkOdf::TO_CHILD, "ID")) {
      GOHWObject *pRank = m_hw.GetObjectByRef("Rank", pStopRank, "RankID");
      GOHWObject *pAltRank
        = m_hw.GetObjectByRef("Rank", pStopRank, "AlternateRankID");
      int firstMappedInput = GOHWObject::getInt(
        pStopRank,
        "MIDINoteNumOfFirstMappedDivisionInputNode",
        manualFirstNote);
      const int incrementToRank = GOHWObject::getInt(
        pStopRank, "MIDINoteNumIncrementFromDivisionToRank", 0);
      int nMappedInputs
        = GOHWObject::getInt(pStopRank, "NumberOfMappedDivisionInputNodes", 0);

      bool isUnused = false;

      if (firstMappedInput < manualFirstNote) {
        // the inputs below the manual compass are not used
        if (nMappedInputs > 0) {
          nMappedInputs -= manualFirstNote - firstMappedInput;
          isUnused = nMappedInputs <= 0;
        }
        firstMappedInput = manualFirstNote;
      }
      if (
        !isUnused && pRank && m_hw.GetFirstLinked(pRank, "Pipe_SoundEngine01")
        && GOHWObject::getInt(pStopRank, "ActionTypeCode", 1) == 1
        && GOHWObject::getInt(pStopRank, "ActionEffectCode", 1) == 1) {
        // the alternate rank method is used only by the stop ranks having an
        // alternate rank
        const bool isTremmed
          = hasTremmedSamples && (tremDefMethod == "sec_layer" || pAltRank);
        std::string tremRankUid;
        const std::string rankUid = GetOrBuildStopRank(
          pRank,
          pAltRank,
          tremDefMethod == "sec_layer",
          isTremmed,
          tremRankUid);

        if (!rankUid.empty()) {
          GOHauptwerkGoSection &rank = m_go[rankUid];

          if (
            std::find(rank.manualUids.begin(), rank.manualUids.end(), manualUid)
            == rank.manualUids.end())
            rank.manualUids.push_back(manualUid);
          if (!tremRankUid.empty() && m_go.count(tremRankUid))
            m_go[tremRankUid].manualUids.push_back(manualUid);
          pStopRank->goWindchestUid = pRank->goWindchestUid;
          pStop->goWindchestUids.push_back(pRank->goWindchestUid);
          pStopRank->SetGoUid(rankUid);
          AddStopRank(
            stop,
            nRanks,
            rankUid,
            tremRankUid,
            firstMappedInput,
            nMappedInputs,
            incrementToRank,
            manualFirstNote,
            firstAccessKeyNb,
            lastAccessKeyNb);
        }
      }
    }

    if (nRanks == 0) {
      // no rank found with the stop ranks: try with the switch controlling
      // the stop, which may activate pipes from the division inputs (some
      // sample sets of Piotr Grabowski)
      //   Stop P> Switch C> SwitchLinkage (condition) C> Switch ... C> Pipe
      //                  P> SwitchLinkage (condition) P> Switch (source)
      //                     P> DivisionInput (MIDI note)
      // assumptions: the tremmed ranks have "trem" in their names and the
      // ranks of the audio channels are in the same order for the tremmed and
      // non tremmed ranks
      std::vector<GOHWObject *> mpRanks;
      std::vector<GOHWObject *> mpTremRanks;
      int firstDivNote = 999;
      int firstPipeNote = 999;
      int nDivInputs = 0;
      std::vector<GOHWObject *> mpControlled;

      CollectSwitchControlledObjects(
        m_hw.GetObjectByRef("Switch", pStop, "ControllingSwitchID"),
        false,
        false,
        mpControlled);
      for (GOHWObject *pCtrl : mpControlled)
        if (
          pCtrl->type == "SwitchLinkage"
          && GOHWObject::hasAttr(pCtrl, "ConditionSwitchID")) {
          GOHWObject *pDivInput = m_hw.GetFirstLinked(
            m_hw.GetObjectByRef("Switch", pCtrl, "SourceSwitchID"),
            "DivisionInput",
            GOHauptwerkOdf::TO_PARENT);
          std::vector<GOHWObject *> mpDestControlled;

          if (pDivInput) {
            nDivInputs++;
            firstDivNote = std::min(
              firstDivNote,
              GOHWObject::getInt(pDivInput, "NormalMIDINoteNumber", 60));
          }
          CollectSwitchControlledObjects(
            m_hw.GetObjectByRef("Switch", pCtrl, "DestSwitchID"),
            false,
            false,
            mpDestControlled);
          for (GOHWObject *pDestCtrl : mpDestControlled)
            if (
              pDestCtrl->type == "Pipe_SoundEngine01"
              && GOHWObject::hasAttr(
                pDestCtrl, "Pitch_Tempered_RankBasePitch64ftHarmonicNum")) {
              // not a noise pipe (a noise has no harmonic number)
              GOHWObject *pRank
                = m_hw.GetObjectByRef("Rank", pDestCtrl, "RankID");

              firstPipeNote = std::min(
                firstPipeNote,
                GOHWObject::getInt(pDestCtrl, "NormalMIDINoteNumber", 60));
              if (
                pRank
                && std::find(mpRanks.begin(), mpRanks.end(), pRank)
                  == mpRanks.end()
                && std::find(mpTremRanks.begin(), mpTremRanks.end(), pRank)
                  == mpTremRanks.end()) {
                if (
                  GOHWObject::getStr(pRank, "Name").find("trem")
                  == std::string::npos)
                  mpRanks.push_back(pRank);
                else
                  mpTremRanks.push_back(pRank);
              }
            }
        }

      const int incrementToRank = firstPipeNote - firstDivNote;

      for (unsigned n = mpRanks.size(), rankI = 0; rankI < n; rankI++) {
        GOHWObject *pRank = mpRanks[rankI];
        GOHWObject *pAltRank
          = rankI < mpTremRanks.size() ? mpTremRanks[rankI] : nullptr;
        std::string tremRankUid;
        const std::string rankUid = GetOrBuildStopRank(
          pRank,
          pAltRank,
          false,
          m_options.isTremmedSamplesConverted && pAltRank,
          tremRankUid);

        if (!rankUid.empty()) {
          GOHauptwerkGoSection &rank = m_go[rankUid];

          if (
            std::find(rank.manualUids.begin(), rank.manualUids.end(), manualUid)
            == rank.manualUids.end())
            rank.manualUids.push_back(manualUid);
          if (!tremRankUid.empty() && m_go.count(tremRankUid))
            m_go[tremRankUid].manualUids.push_back(manualUid);
          pStop->goWindchestUids.push_back(pRank->goWindchestUid);
          AddStopRank(
            stop,
            nRanks,
            rankUid,
            tremRankUid,
            firstDivNote,
            nDivInputs,
            incrementToRank,
            manualFirstNote,
            firstAccessKeyNb,
            lastAccessKeyNb);
        }
      }
    }

    if (nRanks > 0) {
      const int nAccessiblePipes = lastAccessKeyNb - firstAccessKeyNb + 1;

      stop.SetInt("FirstAccessiblePipeLogicalKeyNumber", firstAccessKeyNb);
      stop.SetInt("NumberOfAccessiblePipes", nAccessiblePipes);
      stop.SetInt("NumberOfRanks", nRanks);
      for (int rankN = 1; rankN <= nRanks; rankN++) {
        const std::string prefix = "Rank" + zfill3(rankN);
        const int firstKeyNb = stop.GetInt(prefix + "FirstAccessibleKeyNumber")
          - (firstAccessKeyNb - 1);

        // remove the attributes having the default values
        if (stop.GetInt(prefix + "FirstPipeNumber") == 1) {
          stop.Erase(prefix + "FirstPipeNumber");
          if (stop.GetInt(prefix + "PipeCount") == nAccessiblePipes)
            stop.Erase(prefix + "PipeCount");
        }
        if (firstKeyNb == 1)
          stop.Erase(prefix + "FirstAccessibleKeyNumber");
        else
          stop.SetInt(prefix + "FirstAccessibleKeyNumber", firstKeyNb);
      }
      if (firstAccessKeyNb >= 1 && nAccessiblePipes >= 1)
        res = std::move(stop);
    }
  }
  return res;
}

void GOHauptwerkConverter::BuildRankPipeSamples(
  GOHauptwerkGoSection &ioRank,
  const std::string &pipeId,
  const std::vector<GOHWObject *> &mpSamples,
  bool isRelease,
  int isTremulant,
  int &ioSampleNb) {
  for (GOHWObject *pSampleLink : mpSamples) {
    GOHWObject *pSample = m_hw.GetFirstLinked(pSampleLink, "Sample");
    // the attacks selected by a continuous control value are not converted
    const bool isUsable = pSample
      && (isRelease
          || GOHWObject::getInt(
               pSampleLink, "AttackSelCriteria_HighestCtsCtrlValue", 127)
            == 127);
    const std::optional<std::string> file = isUsable
      ? ConvertFileName(
          GOHWObject::findAttr(pSample, "SampleFilename"),
          GOHWObject::getInt(pSample, "InstallationPackageID"))
      : std::nullopt;

    if (file) {
      ioSampleNb++;

      std::string sampleId;

      if (isRelease)
        sampleId = pipeId + "Release" + zfill3(ioSampleNb);
      else if (ioSampleNb == 1)
        sampleId = pipeId;
      else
        sampleId = pipeId + "Attack" + zfill3(ioSampleNb - 1);
      ioRank.Set(sampleId, *file);
      if (isTremulant >= 0)
        ioRank.SetInt(sampleId + "IsTremulant", isTremulant);
      if (isRelease) {
        const int maxKeyReleaseTime = GOHWObject::getInt(
          pSampleLink, "ReleaseSelCriteria_LatestKeyReleaseTimeMs", -1);
        const int crossfadeLength
          = GOHWObject::getInt(pSampleLink, "ReleaseCrossfadeLengthMs", 0);

        // -1 and 99999 are the default and the infinite time
        if (maxKeyReleaseTime != -1 && maxKeyReleaseTime != 99999)
          ioRank.SetInt(sampleId + "MaxKeyPressTime", maxKeyReleaseTime);
        if (crossfadeLength > 0)
          ioRank.SetInt(
            sampleId + "ReleaseCrossfadeLength",
            std::min(crossfadeLength, 3000));
      } else {
        const int highestVelocity = GOHWObject::getInt(
          pSampleLink, "AttackSelCriteria_HighestVelocity", 127);
        const int crossfadeLength = GOHWObject::getInt(
          pSampleLink, "LoopCrossfadeLengthInSrcSampleMs", 0);

        ioRank.Set(sampleId + "LoadRelease", "N");
        if (highestVelocity < 127)
          ioRank.SetInt(sampleId + "AttackVelocity", 127 - highestVelocity);
        if (crossfadeLength > 0)
          ioRank.SetInt(
            sampleId + "LoopCrossfadeLength", std::min(crossfadeLength, 3000));
      }
    }
  }
}

std::string GOHauptwerkConverter::BuildRank(
  GOHWObject *pRank,
  std::optional<unsigned> altLayerNb,
  GOHWObject *pAltRank,
  std::optional<int> isTremMode) {
  // isTremMode: none - no IsTremulant, the samples of pRank
  //   0 - IsTremulant=0, the samples of pRank
  //   1 - IsTremulant=1, the samples of altLayerNb of pRank or of pAltRank
  //   10 - IsTremulant=0 for the samples of pRank and IsTremulant=1 for the
  //     samples of altLayerNb of pRank or of pAltRank
  std::string rankUid;
  GOHWObject *pRank1 = nullptr;
  GOHWObject *pRank2 = nullptr;
  unsigned layer1Nb = 0;
  unsigned layer2Nb = 0;
  const int tremMode = isTremMode.value_or(-1);

  if (tremMode == -1 || tremMode == 0)
    pRank1 = pRank;
  else if (tremMode == 1) {
    pRank1 = altLayerNb ? pRank : pAltRank;
    layer1Nb = altLayerNb.value_or(0);
  } else if (tremMode == 10) {
    pRank1 = pRank;
    pRank2 = altLayerNb ? pRank : pAltRank;
    layer2Nb = altLayerNb.value_or(0);
  }

  const std::vector<GOHWObject *> mpPipes1 = m_hw.GetLinked(
    pRank1, "Pipe_SoundEngine01", GOHauptwerkOdf::TO_CHILD, "ID");
  const std::vector<GOHWObject *> mpFirstLayers = mpPipes1.empty()
    ? std::vector<GOHWObject *>()
    : m_hw.GetLinked(
        mpPipes1[0],
        "Pipe_SoundEngine01_Layer",
        GOHauptwerkOdf::TO_CHILD,
        "ID");

  if (!mpFirstLayers.empty()) {
    std::map<int, GOHWObject *> mpPipes1ByNote;
    std::map<int, GOHWObject *> mpPipes2ByNote;

    for (GOHWObject *pPipe : mpPipes1)
      mpPipes1ByNote[GOHWObject::getInt(pPipe, "NormalMIDINoteNumber", 60)]
        = pPipe;
    if (pRank2 == pRank1)
      mpPipes2ByNote = mpPipes1ByNote;
    else if (pRank2)
      for (GOHWObject *pPipe : m_hw.GetLinked(
             pRank2, "Pipe_SoundEngine01", GOHauptwerkOdf::TO_CHILD, "ID"))
        mpPipes2ByNote[GOHWObject::getInt(pPipe, "NormalMIDINoteNumber", 60)]
          = pPipe;

    const int firstNote = mpPipes1ByNote.begin()->first;
    const int lastNote = mpPipes1ByNote.rbegin()->first;

    rankUid = "Rank" + zfill3(Organ().Inc("NumberOfRanks"));

    GOHauptwerkGoSection &rank = Section(rankUid);

    rank.Set(
      "Name",
      GOHWObject::getStr(pRank1, "Name") + (tremMode == 1 ? " tremmed" : ""));
    rank.SetInt("FirstMidiNoteNumber", firstNote);
    // OdfEdit uses the number of the pipes: the gaps would shift the notes
    rank.SetInt("NumberOfLogicalPipes", lastNote - firstNote + 1);

    // the windchest group of the first pipe is used for the whole rank
    GOHWObject *pEnclosurePipe = m_hw.GetFirstLinked(
      mpPipes1[0], "EnclosurePipe", GOHauptwerkOdf::TO_PARENT);
    const std::string windchestUid = BuildWindchestGroup(
      m_hw.GetObjectByRef(
        "WindCompartment", mpPipes1[0], "WindSupply_SourceWindCompartmentID"),
      m_hw.GetObjectByRef(
        "ContinuousControl",
        mpFirstLayers[0],
        "AmpLvl_ScalingContinuousControlID"),
      m_hw.GetObjectByRef("Enclosure", pEnclosurePipe, "EnclosureID"));

    rank.Set("WindchestGroup", last3(windchestUid));
    pRank1->goWindchestUid = windchestUid;
    if (pRank2)
      pRank2->goWindchestUid = windchestUid;
    rank.Set("Percussive", "N");

    int rankHarmonicNb = 0;

    for (int note = firstNote; note <= lastNote; note++) {
      const std::string pipeId = "Pipe" + zfill3(note - firstNote + 1);
      auto itPipe1 = mpPipes1ByNote.find(note);
      bool isDummy = true;

      if (itPipe1 != mpPipes1ByNote.end()) {
        GOHWObject *pPipe1 = itPipe1->second;
        auto itPipe2 = mpPipes2ByNote.find(note);
        GOHWObject *pPipe2
          = itPipe2 != mpPipes2ByNote.end() ? itPipe2->second : nullptr;
        const std::vector<GOHWObject *> mpLayers1 = m_hw.GetLinked(
          pPipe1, "Pipe_SoundEngine01_Layer", GOHauptwerkOdf::TO_CHILD, "ID");
        const std::vector<GOHWObject *> mpLayers2 = m_hw.GetLinked(
          pPipe2, "Pipe_SoundEngine01_Layer", GOHauptwerkOdf::TO_CHILD, "ID");
        GOHWObject *pLayer1
          = layer1Nb < mpLayers1.size() ? mpLayers1[layer1Nb] : nullptr;
        GOHWObject *pLayer2
          = layer2Nb < mpLayers2.size() ? mpLayers2[layer2Nb] : nullptr;

        if (pLayer1)
          pLayer1->SetGoUid(rankUid);
        if (pLayer2)
          pLayer2->SetGoUid(rankUid);

        const double pipePitchHz
          = GOHWObject::getFloat(pPipe1, "Pitch_OriginalOrgan_PitchHz", 0);
        const std::vector<GOHWObject *> mpAttacks1 = m_hw.GetLinked(
          pLayer1,
          "Pipe_SoundEngine01_AttackSample",
          GOHauptwerkOdf::TO_CHILD,
          "ID");
        // the second rank is ignored if the first one has no attack
        const std::vector<GOHWObject *> mpAttacks2 = mpAttacks1.empty()
          ? std::vector<GOHWObject *>()
          : m_hw.GetLinked(
              pLayer2,
              "Pipe_SoundEngine01_AttackSample",
              GOHauptwerkOdf::TO_CHILD,
              "ID");
        const int pipeHarmonicNb = GOHWObject::getInt(
          pPipe1, "Pitch_Tempered_RankBasePitch64ftHarmonicNum", 0);

        if (!mpAttacks1.empty()) {
          // the pitch of the first attack sample is used for the whole pipe
          GOHWObject *pSample = m_hw.GetFirstLinked(mpAttacks1[0], "Sample");
          // 0: no pitch tuning, 1: the MIDI note of the sample metadata,
          // 3: Pitch_NormalMIDINoteNumber, 4: Pitch_ExactSamplePitch
          const int pitchMethod
            = GOHWObject::getInt(pSample, "Pitch_SpecificationMethodCode", 0);
          int sampleNote
            = GOHWObject::getInt(pSample, "Pitch_NormalMIDINoteNumber", 0);
          const double samplePitchHz
            = GOHWObject::getFloat(pSample, "Pitch_ExactSamplePitch", 0);

          if (m_options.isPitchFromFileName) {
            std::string fileName
              = GOHWObject::getStr(pSample, "SampleFilename");
            const size_t sepPos = fileName.find_last_of("/\\");

            if (sepPos != std::string::npos)
              fileName = fileName.substr(sepPos + 1);
            if (
              fileName.size() >= 3 && std::isdigit((unsigned char)fileName[0])
              && std::isdigit((unsigned char)fileName[1])
              && std::isdigit((unsigned char)fileName[2])) {
              const int fileNote = std::atoi(fileName.substr(0, 3).c_str());

              if (fileNote >= 1 && fileNote <= 128)
                sampleNote = fileNote;
            }
          }
          if (m_options.isPitchFromMetadata || pitchMethod == 1) {
            const std::optional<std::string> file = ConvertFileName(
              GOHWObject::findAttr(pSample, "SampleFilename"),
              GOHWObject::getInt(pSample, "InstallationPackageID"));
            const std::optional<GOHauptwerkFiles::SamplePitch> samplePitch
              = file ? GOHauptwerkFiles::readSamplePitch(GetAbsolutePath(*file))
                     : std::nullopt;

            if (samplePitch && samplePitch->midiNote > 0) {
              int metadataNote = samplePitch->midiNote
                + (samplePitch->pitchFractionCents > 50 ? 1 : 0);

              if (pipeHarmonicNb != 0 && pipeHarmonicNb != 8) {
                // the MIDI note at the pipe level
                const double f1 = m_OrganBasePitchHz
                  * std::pow(2.0, (metadataNote - 69) / 12.0);
                const double f2 = f1 * 8 / pipeHarmonicNb;

                metadataNote = (int)std::nearbyint(
                  12 * std::log2(f2 / m_OrganBasePitchHz) + 69);
              }
              sampleNote = metadataNote;
            }
          }

          int pitchTuning = 0;

          if (
            samplePitchHz != 0 && pipePitchHz != 0
            && samplePitchHz != pipePitchHz) {
            const int deltaCents
              = (int)(1200.0 * std::log2(pipePitchHz / samplePitchHz));

            if (std::abs(deltaCents) > 10)
              pitchTuning = deltaCents;
          } else if (sampleNote != 0 && sampleNote != note)
            // a sample of another note
            pitchTuning = (note - sampleNote) * 100;

          if (std::abs(pitchTuning) <= 1800) {
            const double gain
              = GOHWObject::getFloat(pLayer1, "AmpLvl_LevelAdjustDecibels", 0);
            // IsTremulant=0 only if the pipe has tremmed samples, else the
            // pipe would be silent when the wave tremulant is on
            const int isTremulant1 = tremMode == 1                       ? 1
              : tremMode == 0 || (tremMode == 10 && !mpAttacks2.empty()) ? 0
                                                                         : -1;
            int nAttacks = 0;
            int nReleases = 0;

            if (std::abs(gain) > 0.01)
              rank.SetFloat(pipeId + "Gain", gain);
            if (rankHarmonicNb == 0)
              rankHarmonicNb = pipeHarmonicNb;
            if (pipeHarmonicNb != 0 && pipeHarmonicNb != rankHarmonicNb)
              rank.SetInt(pipeId + "HarmonicNumber", pipeHarmonicNb);
            if (pitchTuning != 0)
              rank.SetInt(pipeId + "PitchTuning", pitchTuning);

            BuildRankPipeSamples(
              rank, pipeId, mpAttacks1, false, isTremulant1, nAttacks);
            BuildRankPipeSamples(rank, pipeId, mpAttacks2, false, 1, nAttacks);
            if (nAttacks > 1)
              rank.SetInt(pipeId + "AttackCount", nAttacks - 1);

            if (nAttacks > 0) {
              const std::vector<GOHWObject *> mpReleases1 = m_hw.GetLinked(
                pLayer1,
                "Pipe_SoundEngine01_ReleaseSample",
                GOHauptwerkOdf::TO_CHILD,
                "ID");
              const std::vector<GOHWObject *> mpReleases2 = mpReleases1.empty()
                ? std::vector<GOHWObject *>()
                : m_hw.GetLinked(
                    pLayer2,
                    "Pipe_SoundEngine01_ReleaseSample",
                    GOHauptwerkOdf::TO_CHILD,
                    "ID");

              if (!mpReleases1.empty()) {
                BuildRankPipeSamples(
                  rank, pipeId, mpReleases1, true, isTremulant1, nReleases);
                BuildRankPipeSamples(
                  rank, pipeId, mpReleases2, true, 1, nReleases);
                rank.SetInt(pipeId + "ReleaseCount", nReleases);
              }
              isDummy = false;
            }
          } else
            AddNote(
              rankUid + " " + pipeId + ": a pitch tuning of "
              + std::to_string(pitchTuning)
              + " cents is not possible, it is a dummy pipe");
        }
      }
      if (isDummy) {
        // remove what may have been written for the pipe
        for (auto it = rank.attributes.lower_bound(pipeId);
             it != rank.attributes.end() && it->first.rfind(pipeId, 0) == 0;)
          it = rank.attributes.erase(it);
        rank.Set(pipeId, WX_DUMMY);
      }
    }

    if (rankHarmonicNb != 0 && rankHarmonicNb != 8)
      rank.SetInt("HarmonicNumber", rankHarmonicNb);
    pRank1->SetGoUid(rankUid);
    if (pRank2)
      pRank2->SetGoUid(rankUid);
  }
  return rankUid;
}

std::string GOHauptwerkConverter::BuildWindchestGroup(
  GOHWObject *pWindComp, GOHWObject *pContCtrl, GOHWObject *pEnclosure) {
  const std::vector<std::string> ccEnclosureUids
    = pContCtrl ? BuildEnclosures(pContCtrl) : std::vector<std::string>();
  const std::vector<std::string> encEnclosureUids
    = pEnclosure ? BuildEnclosures(pEnclosure) : std::vector<std::string>();
  const std::string windCompUid = pWindComp ? pWindComp->uid : std::string();
  std::string windchestUid;

  // a windchest group corresponds to a wind compartment + a continuous
  // control + an enclosure
  for (const auto &entry : m_go)
    if (
      windchestUid.empty() && entry.first.rfind("WindchestGroup", 0) == 0
      && entry.second.hwWindCompartmentUid == windCompUid
      && entry.second.ccEnclosureUids == ccEnclosureUids
      && entry.second.encEnclosureUids == encEnclosureUids)
      windchestUid = entry.first;

  if (windchestUid.empty()) {
    windchestUid
      = "WindchestGroup" + zfill3(Organ().Inc("NumberOfWindchestGroups"));

    GOHauptwerkGoSection &windchest = Section(windchestUid);
    std::string name
      = pWindComp ? GOHWObject::getStr(pWindComp, "Name") : "Windchest";
    int nEnclosures = 0;

    windchest.hwWindCompartmentUid = windCompUid;
    windchest.ccEnclosureUids = ccEnclosureUids;
    windchest.encEnclosureUids = encEnclosureUids;
    for (const auto *pUids : {&ccEnclosureUids, &encEnclosureUids})
      for (const std::string &enclosureUid : *pUids) {
        windchest.Set("Enclosure" + zfill3(++nEnclosures), last3(enclosureUid));
        name += "+" + m_go[enclosureUid].Get("Name");
      }
    windchest.Set("Name", name);
    windchest.SetInt("NumberOfEnclosures", nEnclosures);
    windchest.SetInt("NumberOfTremulants", 0);
  }
  return windchestUid;
}

std::vector<std::string> GOHauptwerkConverter::BuildEnclosures(
  GOHWObject *pObj) {
  std::vector<std::string> enclosureUids;
  GOHWObject *pContCtrl = nullptr;

  if (pObj->type == "ContinuousControl")
    pContCtrl = pObj;
  else if (pObj->type == "Enclosure")
    pContCtrl = m_hw.GetFirstLinked(
      pObj, "ContinuousControl", GOHauptwerkOdf::TO_PARENT);

  // the visible continuous controls and the latching switches controlling
  // the object, one branch per GO enclosure
  std::vector<std::vector<GOHWObject *>> mpBranches;
  std::set<GOHWObject *> mpVisited;

  if (pContCtrl)
    CollectControllingContinuousControls(pContCtrl, 0, mpBranches, mpVisited);
  if (!mpBranches.empty() && !mpBranches[0].empty())
    for (const auto &mpBranch : mpBranches) {
      std::string enclosureUid;
      int nContCtrls = 0;

      for (GOHWObject *pCtrl : mpBranch)
        if (enclosureUid.empty() && pCtrl->type == "ContinuousControl") {
          nContCtrls++;
          if (!pCtrl->goUid.empty()) {
            // already converted
            enclosureUid = pCtrl->goUid;
            for (GOHWObject *pCtrl2 : mpBranch)
              if (pCtrl2->type == "ContinuousControl")
                pCtrl2->SetGoUid(enclosureUid);
            pObj->SetGoUid(enclosureUid);
            pContCtrl->SetGoUid(enclosureUid);
            enclosureUids.push_back(enclosureUid);
          }
        }

      if (enclosureUid.empty() && nContCtrls > 0) {
        enclosureUid = "Enclosure" + zfill3(Organ().Inc("NumberOfEnclosures"));
        enclosureUids.push_back(enclosureUid);

        GOHauptwerkGoSection &enclosure = Section(enclosureUid);

        enclosure.Set(
          "Name",
          pObj->type == "Enclosure" ? GOHWObject::getStr(pObj, "Name")
                                    : GOHWObject::getStr(mpBranch[0], "Name"));
        enclosure.SetInt("AmpMinimumLevel", 0);
        if (pObj->type == "Enclosure")
          // a real enclosure, the value is set at the end
          enclosure.SetInt("MIDIInputNumber", 0);

        // the panel elements of the controls
        for (GOHWObject *pCtrl : mpBranch) {
          GOHWObject *pImageSetInst = m_hw.GetObjectByRef(
            "ImageSetInstance", pCtrl, "ImageSetInstanceID");
          GOHWObject *pPage = m_hw.GetObjectByRef(
            "DisplayPage", pImageSetInst, "DisplayPageID");

          if (pCtrl->type == "ContinuousControl" && pImageSetInst && pPage) {
            for (unsigned layoutId = 0; layoutId <= m_MaxLayoutId; layoutId++) {
              const std::string &panelUid = pPage->goPanelUids[layoutId];

              if (
                !panelUid.empty()
                && (layoutId == 0 || m_hw.GetObjectByRef("ImageSet", pImageSetInst, "AlternateScreenLayout" + std::to_string(layoutId) + "_ImageSetID"))) {
                const std::string elementUid = NewPanelElement(panelUid);
                GOHauptwerkGoSection &element = Section(elementUid);
                ImageAttributes image;

                element.Set("Type", "Enclosure");
                element.Set("Enclosure", last3(enclosureUid));
                GetImageAttributes(pImageSetInst, image, 1, layoutId);
                element.SetInt("PositionX", image.leftX);
                element.SetInt("PositionY", image.topY);

                int width = image.width.value_or(0);
                int height = image.height.value_or(0);
                GOHWObject *pImageSet = m_hw.GetObjectByRef(
                  "ImageSet", pImageSetInst, "ImageSetID");
                // GrandOrgue supports up to 128 bitmaps
                const int nElements = std::min<int>(
                  128, m_hw.GetLinked(pImageSet, "ImageSetElement").size());
                int nBitmaps = 0;
                bool isContiguous = true;
                std::optional<std::string> prevBitmap;
                std::optional<std::string> prevMask;

                for (int imageIndex = 1;
                     imageIndex <= nElements && isContiguous;
                     imageIndex++) {
                  GetImageAttributes(
                    pImageSetInst, image, imageIndex, layoutId);
                  if (
                    image.bitmapFile && prevBitmap
                    && !IsSameImageSize(
                      *image.bitmapFile, element.Get("Bitmap001"))) {
                    // GrandOrgue requires the same size for all the bitmaps:
                    // use the previous one
                    AddNote(
                      elementUid + ": " + *image.bitmapFile
                      + " has not the size of the first bitmap, the previous "
                        "bitmap is used instead");
                    image.bitmapFile = prevBitmap;
                    image.maskFile = prevMask;
                  }
                  if (image.bitmapFile) {
                    nBitmaps++;
                    prevBitmap = image.bitmapFile;
                    prevMask = image.maskFile;
                    element.Set(
                      "Bitmap" + zfill3(imageIndex), *image.bitmapFile);
                    if (image.maskFile)
                      element.Set("Mask" + zfill3(imageIndex), *image.maskFile);
                    if (width == 0 || height == 0) {
                      const std::optional<GOHauptwerkFiles::ImageSize> size
                        = GOHauptwerkFiles::readImageSize(
                          GetAbsolutePath(*image.bitmapFile));

                      if (size) {
                        width = size->width;
                        height = size->height;
                      }
                    }
                  } else
                    // the bitmaps must be contiguous
                    isContiguous = false;
                }
                element.SetInt("BitmapCount", nBitmaps);
                element.SetInt("Width", width);
                element.SetInt("Height", height);
                // no text displayed over the images
                element.SetInt("TextBreakWidth", 0);
                if (width == 0 || height == 0 || nBitmaps == 0) {
                  // no image in the sample set
                  m_go.erase(elementUid);
                  Section(panelUid).Inc("NumberOfGUIElements", -1);
                }
              }
            }
            pCtrl->SetGoUid(enclosureUid);
          }
        }
      }
    }
  return enclosureUids;
}
