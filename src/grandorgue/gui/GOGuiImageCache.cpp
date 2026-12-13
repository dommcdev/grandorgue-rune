/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOGuiImageCache.h"

#include <cstring>

#include <wx/intl.h>
#include <wx/log.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_PSD
#define STBI_NO_PIC
#define STBI_NO_PNM
#include "stb_image.h"

#include "files/GOOpenedFile.h"
#include "loader/GOLoaderFilename.h"

#include "GOBuffer.h"

#define GOBitmapPrefix "../GO:"

#define BITMAP_LIST                                                            \
  WOOD(01, 02)                                                                 \
  WOOD(03, 04)                                                                 \
  WOOD(05, 06)                                                                 \
  WOOD(07, 08)                                                                 \
  WOOD(09, 10)                                                                 \
  WOOD(11, 12)                                                                 \
  WOOD(13, 14)                                                                 \
  WOOD(15, 16)                                                                 \
  WOOD(17, 18)                                                                 \
  WOOD(19, 20)                                                                 \
  WOOD(21, 22)                                                                 \
  WOOD(23, 24)                                                                 \
  WOOD(25, 26)                                                                 \
  WOOD(27, 28)                                                                 \
  WOOD(29, 30)                                                                 \
  WOOD(31, 32)                                                                 \
  WOOD(33, 34)                                                                 \
  WOOD(35, 36)                                                                 \
  WOOD(37, 38)                                                                 \
  WOOD(39, 40)                                                                 \
  WOOD(41, 42)                                                                 \
  WOOD(43, 44)                                                                 \
  WOOD(45, 46)                                                                 \
  WOOD(47, 48)                                                                 \
  WOOD(49, 50)                                                                 \
  WOOD(51, 52)                                                                 \
  WOOD(53, 54)                                                                 \
  WOOD(55, 56)                                                                 \
  WOOD(57, 58)                                                                 \
  WOOD(59, 60)                                                                 \
  WOOD(61, 62)                                                                 \
  WOOD(63, 64)                                                                 \
  STOP(01)                                                                     \
  STOP(02)                                                                     \
  STOP(03)                                                                     \
  STOP(04)                                                                     \
  STOP(05)                                                                     \
  STOP(06)                                                                     \
  STOP(07)                                                                     \
  PISTON(01)                                                                   \
  PISTON(02)                                                                   \
  PISTON(03)                                                                   \
  PISTON(04)                                                                   \
  PISTON(05)                                                                   \
  LABEL(01)                                                                    \
  LABEL(02)                                                                    \
  LABEL(03)                                                                    \
  LABEL(04)                                                                    \
  LABEL(05)                                                                    \
  LABEL(06)                                                                    \
  LABEL(07)                                                                    \
  LABEL(08)                                                                    \
  LABEL(10)                                                                    \
  LABEL(11)                                                                    \
  LABEL(12)                                                                    \
  LABEL(13)                                                                    \
  LABEL(14)                                                                    \
  LABEL(15)                                                                    \
  ENCLOSURE(A)                                                                 \
  ENCLOSURE(B)                                                                 \
  ENCLOSURE(C)                                                                 \
  ENCLOSURE(D)                                                                 \
  PEDAL(, Wood, Black, 01)                                                     \
  PEDAL(Inverted, Black, Wood, 01)                                             \
  MANUAL(, White, Black, 01)                                                   \
  MANUAL(Inverted, Black, White, 01)                                           \
  MANUAL(Wood, Wood, Black, 01)                                                \
  MANUAL(InvertedWood, Black, Wood, 01)                                        \
  PEDAL(, Wood, Black, 02)                                                     \
  PEDAL(Inverted, Black, Wood, 02)                                             \
  MANUAL(, White, Black, 02)                                                   \
  MANUAL(Inverted, Black, White, 02)                                           \
  MANUAL(Wood, Wood, Black, 02)                                                \
  MANUAL(InvertedWood, Black, Wood, 02)

#define ENCLOSURE(A)                                                           \
  ENC(A, 00)                                                                   \
  ENC(A, 01)                                                                   \
  ENC(A, 02)                                                                   \
  ENC(A, 03)                                                                   \
  ENC(A, 04)                                                                   \
  ENC(A, 05)                                                                   \
  ENC(A, 06)                                                                   \
  ENC(A, 07)                                                                   \
  ENC(A, 08)                                                                   \
  ENC(A, 09)                                                                   \
  ENC(A, 10)                                                                   \
  ENC(A, 11)                                                                   \
  ENC(A, 12)                                                                   \
  ENC(A, 13)                                                                   \
  ENC(A, 14)                                                                   \
  ENC(A, 15)
#define WOOD(A, B)                                                             \
  DECLARE_IMAGE(Wood##A, "wood" #A);                                           \
  DECLARE_IMAGE_ROT(Wood##A, "wood" #B);
#define STOP(A)                                                                \
  DECLARE_IMAGE(drawstop##A##off, "drawstop" #A "_off");                       \
  DECLARE_IMAGE(drawstop##A##on, "drawstop" #A "_on");
#define PISTON(A)                                                              \
  DECLARE_IMAGE(piston##A##off, "piston" #A "_off");                           \
  DECLARE_IMAGE(piston##A##on, "piston" #A "_on");
#define LABEL(A) DECLARE_IMAGE(label##A, "label" #A);
#define ENC(A, B) DECLARE_IMAGE(Enclosure##A##B, "enclosure" #A #B);
#define PEDAL(A, B, C, D)                                                      \
  DECLARE_IMAGE(PedalNatural##B##Up##D, "Pedal" #A #D "Off_Natural");          \
  DECLARE_IMAGE(PedalNatural##B##Down##D, "Pedal" #A #D "On_Natural");         \
  DECLARE_IMAGE(PedalSharp##C##Up##D, "Pedal" #A #D "Off_Sharp");              \
  DECLARE_IMAGE(PedalSharp##C##Down##D, "Pedal" #A #D "On_Sharp");
#define MANUAL(A, B, C, D)                                                     \
  DECLARE_IMAGE(ManualC##B##Up##D, "Manual" #A #D "Off_C");                    \
  DECLARE_IMAGE(ManualC##B##Down##D, "Manual" #A #D "On_C");                   \
  DECLARE_IMAGE(ManualD##B##Up##D, "Manual" #A #D "Off_D");                    \
  DECLARE_IMAGE(ManualD##B##Down##D, "Manual" #A #D "On_D");                   \
  DECLARE_IMAGE(ManualE##B##Up##D, "Manual" #A #D "Off_E");                    \
  DECLARE_IMAGE(ManualE##B##Down##D, "Manual" #A #D "On_E");                   \
  DECLARE_IMAGE(ManualNatural##B##Up##D, "Manual" #A #D "Off_Natural");        \
  DECLARE_IMAGE(ManualNatural##B##Down##D, "Manual" #A #D "On_Natural");       \
  DECLARE_IMAGE(ManualSharp##C##Up##D, "Manual" #A #D "Off_Sharp");            \
  DECLARE_IMAGE(ManualSharp##C##Down##D, "Manual" #A #D "On_Sharp");


#define DECLARE_IMAGE(A, B) const unsigned char *GetImageData_##A(size_t &size);
#define DECLARE_IMAGE_ROT(A, B)

BITMAP_LIST

#undef DECLARE_IMAGE
#undef DECLARE_IMAGE_ROT

#define DECLARE_IMAGE(A, B)                                                    \
  {                                                                            \
    size_t size;                                                               \
    const unsigned char *pData = GetImageData_##A(size);                       \
    RegisterBuiltin(wxT(GOBitmapPrefix B), pData, size);                       \
  }
#define DECLARE_IMAGE_ROT(A, B)                                                \
  {                                                                            \
    size_t size;                                                               \
    const unsigned char *pData = GetImageData_##A(size);                       \
    RegisterBuiltin(wxT(GOBitmapPrefix B), pData, size, true);                 \
  }

void GOGuiImageCache::RegisterBuiltins() { BITMAP_LIST; }

#undef DECLARE_IMAGE
#undef DECLARE_IMAGE_ROT

GOGuiImageCache::GOGuiImageCache(const GOFileStore &fileStore)
  : r_FileStore(fileStore) {
  RegisterBuiltins();
}

GOGuiImageCache::~GOGuiImageCache() = default;

void GOGuiImageCache::RegisterBuiltin(
  const wxString &name,
  const unsigned char *pData,
  size_t size,
  bool isRotated) {
  m_builtins[name] = BuiltinImage{pData, size, isRotated};
}

bool GOGuiImageCache::decode(
  const unsigned char *pData, size_t size, GOImage &outImage) {
  int width = 0;
  int height = 0;
  int nChannels = 0;
  stbi_uc *pPixels = stbi_load_from_memory(
    pData, (int)size, &width, &height, &nChannels, STBI_rgb_alpha);
  const bool isOk = pPixels && width > 0 && height > 0;

  if (isOk) {
    outImage.m_Width = width;
    outImage.m_Height = height;
    outImage.m_Rgba.assign(pPixels, pPixels + (size_t)width * height * 4);
  }
  if (pPixels)
    stbi_image_free(pPixels);
  return isOk;
}

/* As wxImage::Rotate90(true): the top-left pixel goes to the top-right. */
GOImage GOGuiImageCache::rotateClockwise(const GOImage &image) {
  GOImage result;
  const unsigned w = image.m_Width;
  const unsigned h = image.m_Height;

  result.m_Width = h;
  result.m_Height = w;
  result.m_Rgba.resize(image.m_Rgba.size());
  for (unsigned y = 0; y < h; y++)
    for (unsigned x = 0; x < w; x++)
      std::memcpy(
        &result.m_Rgba[((size_t)x * h + (h - 1 - y)) * 4],
        &image.m_Rgba[((size_t)y * w + x) * 4],
        4);
  return result;
}

const GOImage *GOGuiImageCache::AddImage(
  const wxString &filename, const wxString &maskname, GOImage &&image) {
  auto oImage = std::make_unique<GOImage>(std::move(image));
  const GOImage *pImage = oImage.get();

  oImage->m_Id = mo_images.size() + 1;
  mo_images.push_back(std::move(oImage));
  mp_ByName[{filename, maskname}] = pImage;
  return pImage;
}

const GOImage *GOGuiImageCache::GetImage(unsigned id) const {
  return id >= 1 && id <= mo_images.size() ? mo_images[id - 1].get() : nullptr;
}

const GOImage *GOGuiImageCache::GetWoodImage(unsigned woodImageNum) {
  const wxString name
    = wxString::Format(wxT(GOBitmapPrefix "wood%02u"), woodImageNum);

  return m_builtins.count(name) ? LoadImage(name) : nullptr;
}

bool GOGuiImageCache::LoadImageFromFile(
  const wxString &filename, GOImage &outImage) {
  bool result = false;
  auto it = m_builtins.find(filename);

  if (it != m_builtins.end()) {
    const BuiltinImage &builtin = it->second;

    result = decode(builtin.p_data, builtin.m_size, outImage);
    if (result && builtin.m_IsRotated)
      outImage = rotateClockwise(outImage);
  } else {
    GOLoaderFilename name;

    name.Assign(filename);

    std::unique_ptr<GOOpenedFile> file = name.Open(r_FileStore);
    GOBuffer<char> data;

    if (file->ReadContent(data))
      result = decode(
        reinterpret_cast<const unsigned char *>(data.get()),
        data.GetSize(),
        outImage);
  }
  return result;
}

const GOImage *GOGuiImageCache::LoadImage(
  const wxString &filename, const wxString &maskName) {
  auto found = mp_ByName.find({filename, maskName});
  const GOImage *pImage = found != mp_ByName.end() ? found->second : nullptr;

  if (!pImage) {
    GOImage image;

    if (!LoadImageFromFile(filename, image))
      throw wxString::Format(
        _("Failed to open the graphic '%s'"), filename.c_str());

    if (!maskName.IsEmpty()) {
      GOImage mask;

      if (!LoadImageFromFile(maskName, mask))
        throw wxString::Format(
          _("Failed to open the graphic '%s'"), maskName.c_str());
      if (image.m_Width != mask.m_Width || image.m_Height != mask.m_Height)
        throw wxString::Format(
          _("bitmap size of '%s' does not match mask '%s'"),
          filename.c_str(),
          maskName.c_str());

      // White mask pixels make the image transparent there; the image's own
      // alpha is kept elsewhere (as wxImage::SetMaskFromImage + InitAlpha).
      const size_t nPixels = (size_t)image.m_Width * image.m_Height;

      for (size_t pixelI = 0; pixelI < nPixels; pixelI++) {
        const uint8_t *pMask = &mask.m_Rgba[pixelI * 4];

        if (pMask[0] == 0xFF && pMask[1] == 0xFF && pMask[2] == 0xFF)
          image.m_Rgba[pixelI * 4 + 3] = 0;
      }
    }
    pImage = AddImage(filename, maskName, std::move(image));
  }
  return pImage;
}
