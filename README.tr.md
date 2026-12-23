<p align="center">
  <img src=".github/assets/osderdadev-wordmark.svg" alt="OsderdaDev — Software" width="460" />
</p>

<p align="center">
  <strong>OWinLister</strong> · Windows pencere keşfi ve inceleme aracı
</p>

<p align="center">
  <a href="README.md">English</a> · <a href="README.tr.md">Türkçe</a>
</p>

<p align="center">
  <a href="https://osderdadev.com/windowlister"><img src="https://img.shields.io/badge/OsderdaDev-Web%20Sayfa-8b5cf6?style=for-the-badge" alt="OsderdaDev Web Sayfa" /></a>
</p>

<p align="center">
  <a href="https://github.com/Osderda/OWinLister/stargazers"><img src="https://img.shields.io/github/stars/Osderda/OWinLister?style=flat-square&color=8b5cf6" alt="GitHub yıldızları" /></a>
  <a href="https://github.com/Osderda/OWinLister/network/members"><img src="https://img.shields.io/github/forks/Osderda/OWinLister?style=flat-square&color=64748b" alt="GitHub çatalları" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-22c55e?style=flat-square" alt="MIT Lisansı" /></a>
  <a href=".github/workflows/ci.yml"><img src="https://img.shields.io/github/actions/workflow/status/Osderda/OWinLister/ci.yml?style=flat-square&label=Windows%20derlemesi" alt="Windows CI derleme durumu" /></a>
  <img src="https://hits.sh/github.com/Osderda/OWinLister.svg?style=flat-square&label=depo%20g%C3%B6r%C3%BCnt%C3%BClenme&color=06b6d4" alt="Depo görüntülenme sayısı" />
  <img src="https://img.shields.io/badge/C%2B%2B-20-6b5ce7?style=flat-square" alt="C++20" />
  <img src="https://img.shields.io/badge/Aray%C3%BCz-WinUI%203-0078d4?style=flat-square" alt="WinUI 3" />
  <img src="https://img.shields.io/badge/platform-Windows%2010%20%2F%2011-475569?style=flat-square" alt="Windows 10 ve 11" />
</p>

---
<img src="https://osderdadev.com/_next/image?url=%2Fimages%2Fowinlister-ui.png&w=1080&q=75"/>
<img src="https://osderdadev.com/_next/image?url=%2Fimages%2Fowinlister-details.png&w=1080&q=75"/>
---
OWinLister, C++20 ve WinUI 3 ile geliştirilen yerel bir Windows aracıdır. Gizli ve araç pencereleri dâhil üst düzey pencereleri tek bir aranabilir listede bulup incelemeni sağlar.

> **Web Sayfa:** [osderdadev.com/windowlister](https://osderdadev.com/windowlister) · **Sorun bildir:** [GitHub Issues](https://github.com/OsderdaDev/OWinLister/issues)

## Özellikler

- **Canlı tarama:** Pencereleri arka plan iş parçacığında tarar; listeyi veya kaydırma konumunu sıfırlamadan değişiklikleri uygular.
- **Hızlı arama:** Başlık, süreç adı veya yolu, PID, HWND ve pencere sınıfına göre arama.
- **Esnek filtreler:** Seçeneklerden gizli, 0×0 boyutlu, başlıksız, sahipli ve araç pencerelerini listeye katma.
- **Sıralama:** Başlık, süreç, PID, boyut, durum ve stil değerlerine göre artan veya azalan sıralama. Yeni veya kısa süre önce kapanan pencereleri öne alma.
- **Ayrıntılı inceleme:** Pencere sınıfı, konum ve boyut, sahip ve üst pencere, durum, stil değerleri ve çözümlenmiş `WS_*` / `WS_EX_*` bayrakları.
- **Seçim ve işlemler:** Tek satır seç veya Ctrl+tık ile birden fazla satır seç. Sağ tık menüsünden pencereleri göster, gizle, küçült, büyüt, ortala, öne al veya kapat.
- **Dışa aktarma ve kopyalama:** Görüntülenen satırları CSV olarak kaydet veya seçili pencere ayrıntılarını kopyala.
- **Olay vurgusu:** Yeni açılan ve kısa süre önce kapanan pencereler geçici durum rengi alır; renk liste arka planına doğru solar.
- **Tanılama:** Debug derlemesi konsola günlük yazar; uygulama ayrıca kullanıcıya özel bir tanı dosyası tutar.

## Arama örnekleri

```text
pid:1234
name:chrome
title:"Ayarlar"
class:CabinetWClass
path:windows
hwnd:0x123
state:hidden
-name:explorer
```

Tüm koşulların eşleşmesi için terimleri boşlukla ayır. Eşleşmeleri hariç tutmak için terimin başına `-` koy. Boşluk içeren değerleri tırnak içine al.

## Klavye kısayolları

| Kısayol | İşlem |
| --- | --- |
| `F5` | Pencere listesini yenile |
| `Ctrl+F` | Arama alanına git |
| `Ctrl+E` | Görüntülenen satırları CSV olarak dışa aktar |

## Gereksinimler

- Windows 10 22H2 veya Windows 11, x64.
- **C++ ile masaüstü geliştirme** workload kurulu Visual Studio 2026.
- CMake, Ninja ve WinApp CLI.
- Derleme bilgisayarında Windows App SDK 1.8 geliştirme paketleri.

## Derleme

Önce proje bağımlılıklarını geri yükle:

```powershell
winapp restore
```

Ardından repo klasörünü Visual Studio’da **File → Open → Folder** ile aç ve `x64-Debug` ya da `x64-Release` preset’ini seç. PowerShell üzerinden de derleyebilirsin:

```powershell
cmake --preset x64-Debug
cmake --build --preset x64-Debug

cmake --preset x64-Release
cmake --build --preset x64-Release
```

`x64-Debug` tarama ve hata günlükleri için konsol açar. `x64-Release` normal masaüstü uygulaması olarak derlenir.

## Dağıtım

MSVC C/C++ çalışma zamanı uygulamaya statik bağlanır (`/MT`); kullanıcıların VC++ Redistributable kurması gerekmez. Windows App SDK bootstrap ve bulunan diğer yardımcı DLL’ler exe yanındaki `runtimes/x64` klasörüne kopyalanır.

**Windows App SDK Framework:** Bu CMake derlemesi Framework paketini şu anda uygulamaya katmaz. WinUI 3 uygulamasının çalışması için hedef bilgisayarda uyumlu Windows App SDK Runtime/Framework bulunmalıdır. Hiçbir kurulum gerektirmeyen dağıtım için self-contained Framework payload’ı ve buna uygun C++ / registration-free WinRT yapılandırması da gerekir. Ayrıntılar için Microsoftun [self-contained dağıtım kılavuzuna](https://learn.microsoft.com/windows/apps/package-and-deploy/self-contained-deploy/deploy-self-contained-apps) bak.

## Güvenlik ve kapsam

OWinLister `EnumWindows`, `GetWindowText`, `GetWindowRect`, `GetWindowLongPtr`, DWM pencere durumu sorguları ve `PROCESS_QUERY_LIMITED_INFORMATION` ile `QueryFullProcessImageName` kullanır. Kod/shell inject etmez, diğer süreçlerin belleğini okumaz veya yazmaz, hook ya da sürücü kullanmaz veya yönetici yetkisi istemez.

Korunan procları görüntü yoluna erişimi engelleyebilir; window taraması devam eder. Pencere komutları yalnızca kullanıcı seçim yapıp komutu başlattığında çalışır. Bu tasarım her üçüncü taraf anti-cheat politikasına uyumluluk garantisi vermez.

Ayarlar ve diag günlükleri `%LOCALAPPDATA%\OWinLister` altındadır. Debug günlüklerini paylaşmadan önce kullanıcı adlarını, özel yolları ve pencere başlıklarını kaldır.

## Katkı ve güvenlik bildirimi

Katkı yönergeleri için [CONTRIBUTING.md](CONTRIBUTING.md), güvenlik bildirimi için [SECURITY.md](SECURITY.md) 'a göz gezdir.

## Lisans

OWinLister MIT Lisansı ile dağıtılır. Ayrıntılar için [LICENSE](LICENSE) dosyasına bak.

