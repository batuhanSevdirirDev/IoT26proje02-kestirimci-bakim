# Bağlayıcı komutu uzun olduğu için SCons onu geçici bir dosyaya yazar ve ld.exe komutu oradan okur.
# SCons 4.11.1 bu dosyayı varsayılan olarak UTF-8 ile yazıyor. ld.exe ise dosyayı Windows'un kod
# sayfasıyla (bu bilgisayarda 1254, Türkçe) okuyor. Proje yolundaki Türkçe harfler (Eski_Kullanıcı)
# bu yüzden bozuk okunur ve ld.exe firmware.map dosyasını açamaz; derleme bağlama adımında durur.
# "mbcs", Windows'un o an kullandığı kod sayfası demektir. Diğer işletim sistemlerinde ayar değişmez.
Import("env")
import sys

if sys.platform == "win32":
    env["TEMPFILEENCODING"] = "mbcs"
