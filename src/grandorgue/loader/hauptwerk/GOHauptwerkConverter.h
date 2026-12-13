/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-3.0 or later (https://www.gnu.org/licenses/gpl-3.0.html), as
 * a port of OdfEdit (https://github.com/GrandOrgue/OdfEdit).
 */

#ifndef GOHAUPTWERKCONVERTER_H
#define GOHAUPTWERKCONVERTER_H

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <wx/string.h>

#include "GOHauptwerkFiles.h"
#include "GOHauptwerkGoSection.h"
#include "GOHauptwerkObjects.h"

/**
 * Converts an unencrypted Hauptwerk organ definition file
 * (*.Organ_Hauptwerk_xml) into an in-memory GrandOrgue organ definition (the
 * section -> key -> value map read by GOConfigReaderDB).
 *
 * This is a C++ port of the Hauptwerk to GrandOrgue converter of OdfEdit by
 * Eric Turpault (https://github.com/GrandOrgue/OdfEdit, class C_ODF_HW2GO).
 * The conversion follows OdfEdit step by step; the method names follow the
 * OdfEdit function names (GO_ODF_build_Xxx_object -> BuildXxx). Some OdfEdit
 * bugs are fixed and the compact Hauptwerk format is handled more robustly.
 *
 * The produced sample and image paths are relative to the directory of the
 * Hauptwerk ODF (OrganDefinitions/), like
 * ..\OrganInstallationPackages\000123\Pipe\Name.wav, with the actual case of
 * the files on the disk.
 */
class GOHauptwerkConverter {
public:
  /** The conversion options of OdfEdit */
  struct Options {
    /** convert the tremmed samples (as wave tremulants) */
    bool isTremmedSamplesConverted = true;
    /** put the tremmed samples in separate ranks instead of IsTremulant=1 */
    bool areTremmedSamplesSeparated = false;
    /** convert the alternate screen layouts into additional panels */
    bool areAltLayoutsConverted = false;
    /** do not convert the key action noises */
    bool areKeyNoisesSkipped = false;
    /** convert the ranks not used by any stop */
    bool areUnusedRanksConverted = false;
    /** take the sample pitch from the 3 first digits of the file name */
    bool isPitchFromFileName = false;
    /** take the sample pitch from the wave metadata for all samples */
    bool isPitchFromMetadata = false;
  };

  /** The GrandOrgue ODF content as read by GOConfigReaderDB */
  using OdfContent = std::map<wxString, std::map<wxString, wxString>>;

private:
  /** the settings of BuildSwitchControllingObjects (settings_dic) */
  struct SwitchSettings {
    /** Switch, General, Divisional, Set or GC */
    std::string type;
    /** the uid of the GO object controlled by the panel elements */
    std::string panelElementObject;
    /** the GCState of the controlling GO switches */
    int gcState = 0;
    /** the uid of the GO manual of the controlled object, may be empty */
    std::string manualUid;
    /** the number of the found controlling objects */
    int nControlling = 0;
    /** the switch closing a loop of switches */
    GOHWObject *p_LoopSwitch = nullptr;
  };

  /** the attributes of an image (HW_ODF_get_image_attributes) */
  struct ImageAttributes {
    std::string name;
    int leftX = 0;
    int topY = 0;
    std::optional<int> width;
    std::optional<int> height;
    std::optional<int> widthTiling;
    std::optional<int> heightTiling;
    std::optional<int> clickLeft;
    std::optional<int> clickRight;
    std::optional<int> clickTop;
    std::optional<int> clickBottom;
    std::optional<int> packageId;
    /** the GO relative path of the bitmap, if found */
    std::optional<std::string> bitmapFile;
    /** the GO relative path of the transparency mask, if any */
    std::optional<std::string> maskFile;
  };

  /** the attributes of a text (HW_ODF_get_text_attributes) */
  struct TextAttributes {
    std::string text;
    int x = 0;
    int y = 0;
    std::string posRelativeToImage;
    int boxWidth = 0;
    int boxHeight = 0;
    std::string fontName;
    int fontSize = 10;
    int fontWeight = 2;
    int red = 0;
    int green = 0;
    int blue = 0;
    int hAlign = 0;
    int vAlign = 1;
    GOHWObject *p_ImageSetInstance = nullptr;
    ImageAttributes image;
  };

  /** the attack and the release noise pipes of one audio channel */
  struct NoisePipes {
    GOHWObject *p_Attack = nullptr;
    GOHWObject *p_Release = nullptr;
  };

  Options m_options;
  GOHauptwerkOdf m_hw;
  GOHauptwerkFiles m_files;
  std::map<std::string, GOHauptwerkGoSection> m_go;
  /** the sizes of the image files by GO file name */
  std::map<std::string, std::optional<GOHauptwerkFiles::ImageSize>>
    m_ImageSizes;
  /** the uids returned by GetFreeUidInManual() */
  std::set<std::string> m_ReservedUids;
  std::vector<std::string> m_warnings;
  std::vector<std::string> m_notes;
  unsigned m_NMissingFiles = 0;

  wxString m_OdfDir;
  wxString m_SampleSetDir;
  unsigned m_MaxLayoutId = 0;
  double m_OrganBasePitchHz = 440.0;
  std::string m_LastManualUid = "Manual001";
  int m_ExtObjectId = 700;
  GOHWObject *p_General = nullptr;
  GOHWObject *p_DefaultDisplayPage = nullptr;
  GOHWObject *p_ConsoleDisplayPage = nullptr;

  /*
   * GOHauptwerkConverter.cpp: the organ, the panels, the images, the labels,
   * the helpers and the final passes
   */
  void AddWarning(const std::string &message);
  void AddNote(const std::string &message) { m_notes.push_back(message); }
  GOHauptwerkGoSection &Section(const std::string &uid) { return m_go[uid]; }
  GOHauptwerkGoSection &Organ() { return m_go["Organ"]; }
  bool AddChild(const std::string &parentUid, const std::string &childUid);
  int CountChildren(const std::string &parentUid, const std::string &type);
  void ApplyChildrenRefs(const std::string &parentUid);
  void ConvertDivisionalRefs();
  std::string GetFreeUidInManual(
    const std::string &manualUid, const std::string &type);
  void SetEnclosuresMidiInputNumbers();
  std::optional<std::string> ConvertFileName(
    const std::string *pHwFileName, std::optional<int> packageId);
  wxString GetAbsolutePath(const std::string &goFileName) const;
  std::optional<GOHauptwerkFiles::ImageSize> GetImageSize(
    const std::string &goFileName);
  bool IsSameImageSize(
    const std::string &goFileName1, const std::string &goFileName2);
  void EnsureSameOnOffImageSizes(
    const std::string &elementUid,
    const std::string &onKey,
    const std::string &offKey,
    const std::string &onMaskKey,
    const std::string &offMaskKey,
    GOHauptwerkGoSection &ioElement);
  bool GetImageAttributes(
    GOHWObject *pObj,
    ImageAttributes &outAttrs,
    std::optional<int> imageIndex,
    unsigned layoutId);
  void GetTextAttributes(GOHWObject *pTextInst, TextAttributes &outAttrs);
  std::string NewPanelElement(const std::string &panelUid);
  bool BuildOrgan();
  std::string BuildPanel(GOHWObject *pPage);
  void UpdatePanelSize(const std::string &panelUid, int x, int y);
  void BuildImage(
    GOHWObject *pImageSetInst, unsigned layoutId, const std::string &panelUid);
  void BuildLabel(GOHWObject *pTextInst, const std::string &panelUid);

  /*
   * GOHauptwerkConverterManual.cpp: the manuals, the key images and the key
   * noises
   */
  void CollectKeyboardControlledObjects(
    GOHWObject *pKeyboard,
    GOHWObject *&ioPDivision,
    GOHWObject *&ioPKeysKeyboard,
    std::vector<GOHWObject *> &ioMpImageKeyboards,
    std::set<GOHWObject *> &ioMpVisited);
  std::string BuildManual(GOHWObject *pObj);
  void BuildManualKeyImageByKeyType(
    GOHWObject *pKeyImageSet,
    const std::string &hwKeyType,
    GOHauptwerkGoSection &panelElement,
    const std::string &goKeyType,
    unsigned layoutId);
  std::optional<int> BuildManualKeyImageBySwitch(
    GOHWObject *pSwitch,
    GOHWObject *pNextSwitch,
    GOHauptwerkGoSection &panelElement,
    const std::string &manualUid,
    int goKeyNb,
    unsigned layoutId,
    std::optional<int> xPosRef);
  void BuildManualNoise(GOHWObject *pKeyboard);
  void AddManualNoisePipe(
    std::map<int, std::map<int, NoisePipes>> &ioPipesByChannel,
    GOHWObject *pPipe,
    int midiNote,
    bool isAttack);

  /*
   * GOHauptwerkConverterSwitch.cpp: the drawstops, the switch network, the
   * buttons, the couplers, the tremulants and the combinations
   */
  void CollectSwitchControlledObjects(
    GOHWObject *pSwitch,
    bool isLinkageInverted,
    bool canControlKeys,
    std::vector<GOHWObject *> &ioMpControlled);
  void CollectControllingContinuousControls(
    GOHWObject *pContCtrl,
    unsigned branchNb,
    std::vector<std::vector<GOHWObject *>> &ioMpBranches,
    std::set<GOHWObject *> &ioMpVisited);
  bool IsNoiseRelease(GOHWObject *pPipe, bool isRelease);
  int GetPipeAudioChannelId(GOHWObject *pPipe);
  std::string BuildDrawstopControlledObject(GOHWObject *pObj);
  std::string BuildSwitchControllingObjects(
    GOHWObject *pObj, SwitchSettings &ioSettings, int recLevel = 0);
  std::string BuildSwitchEffects(GOHWObject *pSwitch);
  std::string BuildSwitch(
    const std::string &name,
    const std::string &function = std::string(),
    const std::vector<std::string> &inputUids = {},
    bool isDefaultEngaged = false,
    int gcState = -1,
    bool isStoredInCombinations = true);
  void BuildPanelElementButton(
    GOHWObject *pSwitch,
    const std::string &buttonType,
    const std::string &controlledUid = std::string(),
    const std::string &manualUid = std::string());
  std::optional<GOHauptwerkGoSection> BuildCouplerAttributes(
    GOHWObject *pKeyAction);
  std::optional<GOHauptwerkGoSection> BuildTremulantAttributes(
    GOHWObject *pTremulant);
  std::optional<GOHauptwerkGoSection> BuildCombinationAttributes(
    GOHWObject *pCombination);

  /*
   * GOHauptwerkConverterRank.cpp: the stops, the ranks, the windchest groups
   * and the enclosures
   */
  std::optional<GOHauptwerkGoSection> BuildStopNoisesAttributes(
    const std::vector<GOHWObject *> &mpAttackPipes,
    const std::vector<GOHWObject *> &mpReleasePipes);
  void AddStopRank(
    GOHauptwerkGoSection &ioStop,
    int &ioNRanks,
    const std::string &rankUid,
    const std::string &tremRankUid,
    int firstMappedInput,
    int nMappedInputs,
    int incrementToRank,
    int manualFirstMidiNote,
    int &ioFirstAccessKeyNb,
    int &ioLastAccessKeyNb);
  std::string GetOrBuildStopRank(
    GOHWObject *pRank,
    GOHWObject *pAltRank,
    bool isSecondLayer,
    bool hasTremmedSamples,
    std::string &outTremRankUid);
  std::optional<GOHauptwerkGoSection> BuildStopPipesAttributes(
    GOHWObject *pStop, const std::string &tremDefMethod);
  void BuildRankPipeSamples(
    GOHauptwerkGoSection &ioRank,
    const std::string &pipeId,
    const std::vector<GOHWObject *> &mpSamples,
    bool isRelease,
    int isTremulant,
    int &ioSampleNb);
  std::string BuildRank(
    GOHWObject *pRank,
    std::optional<unsigned> altLayerNb = std::nullopt,
    GOHWObject *pAltRank = nullptr,
    std::optional<int> isTremMode = std::nullopt);
  std::string BuildWindchestGroup(
    GOHWObject *pWindComp, GOHWObject *pContCtrl, GOHWObject *pEnclosure);
  std::vector<std::string> BuildEnclosures(GOHWObject *pObj);

public:
  /** Creates a converter with the default options */
  GOHauptwerkConverter() {}
  /** Creates a converter with the given options */
  explicit GOHauptwerkConverter(const Options &options) : m_options(options) {}

  /**
   * @return true if the file name is a Hauptwerk organ definition file name
   *   (*.Organ_Hauptwerk_xml or *.Organ.Hauptwerk.xml, case insensitive)
   */
  static bool isHauptwerkOdfPath(const wxString &path);

  /**
   * Reads a Hauptwerk organ definition file, computes its hash (the same
   * algorithm as GOConfigFileReader::GetHash() over the raw file bytes) and
   * decompresses it if it is gzipped. Throws a wxString on failure.
   * @param path the file path
   * @param outXml the XML data
   * @param outHash the hash of the file
   */
  static void readOdfFile(
    const wxString &path, std::string &outXml, wxString &outHash);

  /**
   * Converts a Hauptwerk organ definition. Throws a wxString if the data is
   * not an unencrypted Hauptwerk organ definition.
   * @param xml the XML data of the organ definition
   * @param odfPath the path of the organ definition file. The sample set
   *   root is the parent of its directory
   */
  void Convert(const std::string &xml, const wxString &odfPath);

  /** @return the built GrandOrgue sections by uid */
  const std::map<std::string, GOHauptwerkGoSection> &GetSections() const {
    return m_go;
  }

  /** @return the built GrandOrgue ODF content */
  OdfContent GetContent() const;

  /** @return the problems found while converting */
  const std::vector<std::string> &GetWarnings() const { return m_warnings; }

  /**
   * @return the minor conversion remarks that do not need the attention of
   *   the user (for example the pipes that can't be retuned, which are
   *   usually not used by any stop)
   */
  const std::vector<std::string> &GetNotes() const { return m_notes; }

  /** @return the number of the referenced files that were not found */
  unsigned GetNMissingFiles() const { return m_NMissingFiles; }
};

#endif /* GOHAUPTWERKCONVERTER_H */
