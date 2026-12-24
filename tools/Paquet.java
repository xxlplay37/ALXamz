// Ajoute classes.dex à l'APK d'aapt2, puis aligne et signe. java -cp apksig.jar Paquet.java base.apk classes.dex cle.p12 sortie.apk
import com.android.apksig.ApkSigner;
import com.android.apksig.ApkVerifier;
import java.io.*;
import java.nio.file.*;
import java.security.*;
import java.security.cert.X509Certificate;
import java.util.*;
import java.util.zip.*;

public class Paquet {
    public static void main(String[] a) throws Exception {
        File tmp = new File(a[0] + ".complet");
        try (ZipFile z = new ZipFile(a[0]); ZipOutputStream o = new ZipOutputStream(new FileOutputStream(tmp))) {
            for (ZipEntry e : Collections.list(z.entries())) ajoute(o, e.getName(), z.getInputStream(e).readAllBytes(), e.getMethod());
            ajoute(o, "classes.dex", Files.readAllBytes(Paths.get(a[1])), ZipEntry.DEFLATED);
        }
        char[] mdp = "alxamz".toCharArray();
        KeyStore k = KeyStore.getInstance("PKCS12");
        try (InputStream s = new FileInputStream(a[2])) { k.load(s, mdp); }
        ApkSigner.SignerConfig c = new ApkSigner.SignerConfig.Builder("ALXAMZ", (PrivateKey) k.getKey("alxamz", mdp), List.of((X509Certificate) k.getCertificate("alxamz"))).build();
        new ApkSigner.Builder(List.of(c)).setInputApk(tmp).setOutputApk(new File(a[3])).build().sign();
        ApkVerifier.Result r = new ApkVerifier.Builder(new File(a[3])).build().verify();
        if (!r.isVerified()) throw new Exception("signature invalide : " + r.getErrors());
        tmp.delete();
    }
    static void ajoute(ZipOutputStream o, String n, byte[] d, int m) throws IOException {
        ZipEntry e = new ZipEntry(n);
        e.setTime(1577836800000L);
        e.setMethod(m);
        if (m == ZipEntry.STORED) {
            CRC32 c = new CRC32();
            c.update(d);
            e.setCrc(c.getValue());
            e.setSize(d.length);
        }
        o.putNextEntry(e);
        o.write(d);
        o.closeEntry();
    }
}
