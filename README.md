# ImagEditor

Qt 6 ve OpenCV ile yazılmış masaüstü görüntü düzenleyici. Sunucu gerektirmez; kullanıcının bu
bilgisayardaki tüm verisi yerel bir SQLite dosyasında tutulur:

```
%LOCALAPPDATA%\ImagEditor\history.db
```

| Tablo      | İçerik                                                              |
|------------|---------------------------------------------------------------------|
| `images`   | Kaydedilen görüntüler: dosya yolu, işlemler, boyut, küçük önizleme, tarih |
| `recent`   | Son açılan 10 dosya                                                 |
| `settings` | Pencere konumu, dil, JPEG kalitesi, son kullanılan klasörler        |

## Özellikler

- 12 efekt, görüntünün altındaki şeritte kendi küçük önizlemeleriyle: orijinal, siyah-beyaz, sepya,
  karikatür, karakalem, termal, poster, piksel, kenarlar, kabartma, eşikleme (Otsu ile otomatik
  eşik), negatif. Her efektin kendi ayarı ve bir yoğunluk (karışım) kaydırıcısı vardır
- Ayarlar: parlaklık, kontrast, doygunluk, sıcaklık, keskinlik, bulanıklık, vinyet
- Her kaydırıcının yanındaki kutuya değer elle yazılabilir (Enter ile uygulanır);
  kaydırıcıya çift tıklamak onu varsayılana döndürür
- Canlı histogram: RGB kanalları ya da ışık; ortalama, gölge/parlak kırpılma oranı,
  fareyle üzerine gelince o değerdeki piksel oranı
- Döndürme, yatay/dikey çevirme, fareyle kırpma
- Geri al / yinele (100 adım), tümünü sıfırla
- Önce/sonra karşılaştırma (Karşılaştır düğmesi ya da Boşluk tuşu basılı)
- Geçmiş penceresi: kaydedilen görüntüler küçük resimleriyle; aç, klasörde göster, kaldır
- Son açılan dosyalar, JPEG kalite ayarı, JPG / PNG / BMP açma ve kaydetme
- Türkçe ve İngilizce arayüz (Görünüm > Dil; varsayılan Windows dili)
- Canlı önizleme ekran boyutunda hesaplanır; tam çözünürlük yalnızca kayıtta işlenir

### Kısayollar

| Tuş | İşlem | Tuş | İşlem |
|-----|-------|-----|-------|
| Ctrl+O | Aç | Ctrl+L / Ctrl+R | Sola / sağa döndür |
| Ctrl+S | Farklı kaydet | H / V | Yatay / dikey çevir |
| Ctrl+W | Görüntüyü kapat | C | Kırp (Enter uygular, Esc iptal) |
| Ctrl+Z | Geri al | Boşluk (basılı) | Orijinali göster |
| Ctrl+Y | Yinele | Ctrl+H | Geçmiş |

## Windows'ta derleme

Gerekenler: Qt 6 (MinGW 64-bit) ve Qt ile gelen CMake, Ninja, MinGW araçları (`C:\Qt` altında).
Kurulum dosyası için ayrıca [Inno Setup 6](https://jrsoftware.org/isinfo.php).

```powershell
# dist\ImagEditor\ImagEditor.exe (klasör başka bilgisayara olduğu gibi kopyalanabilir)
powershell -ExecutionPolicy Bypass -File scripts\build.ps1

# ayrıca dist\ImagEditor-<sürüm>-setup.exe
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Installer
```

İlk çalıştırmada OpenCV (yalnızca `core` ve `imgproc`) `deps\` klasörüne indirilip statik olarak
derlenir. Qt farklı bir yerdeyse: `scripts\build.ps1 -QtRoot D:\Qt -QtVersion 6.12.0`

WebP ve TIFF desteği için Qt Maintenance Tool'dan **Qt Image Formats** modülünü kurmak yeterlidir;
uygulama desteklenen biçimleri kendiliğinden listeler.

Çeviri metinleri `translations/imageditor_tr.ts` dosyasındadır (Qt Linguist ile düzenlenebilir).
