#include <sstream>
#include <tiffio.hxx>

int main()
{
  std::ostringstream os;
  TIFF *tiff = TIFFStreamOpen("memory", &os);
  if (!tiff) return 1;
  TIFFSetField(tiff, TIFFTAG_IMAGEWIDTH, 1);
  TIFFSetField(tiff, TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(tiff, 0));
  unsigned char row[4] = {0, 0, 0, 0};
  TIFFWriteScanline(tiff, row, 0, 0);
  TIFFClose(tiff);
  return 0;
}
