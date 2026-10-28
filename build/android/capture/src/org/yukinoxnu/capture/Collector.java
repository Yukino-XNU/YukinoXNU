package org.yukinoxnu.capture;

import android.content.Context;
import android.os.Build;
import org.json.JSONObject;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.security.MessageDigest;
import java.text.SimpleDateFormat;
import java.util.*;
import java.util.concurrent.*;
import java.util.zip.*;

/** Explicit read-only root commands. Outputs always belong to the app UID. */
public final class Collector {
    public interface Progress { void update(String message); }
    private final File dir;
    private final Progress progress;
    private final List<Map<String,Object>> records=new ArrayList<>();
    private final ExecutorService readers=Executors.newFixedThreadPool(2);
    private final Map<String,Object> report=new LinkedHashMap<>();
    private static final class Result {
        int exit; boolean timeout,truncated; File file;
        boolean ok() { return exit==0 && !timeout && !truncated; }
    }
    private Collector(Context context,Progress p) throws IOException {
        progress=p;
        File base=new File(context.getFilesDir(),"captures");
        dir=new File(base,new SimpleDateFormat("yyyyMMdd-HHmmss",Locale.ROOT).format(new Date())+"-"+UUID.randomUUID().toString().substring(0,8));
        if (!dir.mkdirs()) throw new IOException("无法创建采集目录");
    }
    private static String quote(String s) { return "'"+s.replace("'","'\\''")+"'"; }
    private static void drain(InputStream in,OutputStream out,long limit,boolean[] cut) throws IOException {
        byte[] b=new byte[16384];long used=0;
        try (InputStream source=in;OutputStream target=out) {
            int n;
            while ((n=source.read(b))!=-1) {
                int keep=(int)Math.min(n,Math.max(0,limit-used));
                if (keep>0) target.write(b,0,keep);
                used+=n;if (used>limit) cut[0]=true;
            }
        }
    }
    private Result run(String name,String command,long cap,int seconds,boolean first) throws Exception {
        progress.update("正在读取："+name);
        File output=new File(dir,name);File parent=output.getParentFile();
        if (!parent.exists() && !parent.mkdirs()) throw new IOException("创建输出目录失败");
        String shell=first ? command:"/system/bin/toybox timeout -s KILL "+seconds+" /system/bin/sh -c "+quote(command);
        Process process=new ProcessBuilder("su","-c",shell).start();process.getOutputStream().close();
        boolean[] cut={false},errCut={false};ByteArrayOutputStream errors=new ByteArrayOutputStream();
        Future<?> stdout=readers.submit(()->{try { drain(process.getInputStream(),new FileOutputStream(output),cap,cut); } catch(IOException e) { throw new UncheckedIOException(e); }});
        Future<?> stderr=readers.submit(()->{try { drain(process.getErrorStream(),errors,16384,errCut); } catch(IOException e) { throw new UncheckedIOException(e); }});
        Result r=new Result();r.file=output;
        try {
            r.timeout=!process.waitFor(first ? 90:seconds+4,TimeUnit.SECONDS);
            if (r.timeout) process.destroyForcibly();
            try { stdout.get(3,TimeUnit.SECONDS);stderr.get(3,TimeUnit.SECONDS); }
            catch (TimeoutException e) {process.getInputStream().close();process.getErrorStream().close();throw new IOException("采集输出未结束："+name);}
            r.exit=process.isAlive() ? -1:process.exitValue();r.truncated=cut[0];
        } finally { if (process.isAlive()) process.destroyForcibly(); }
        Map<String,Object> item=new LinkedHashMap<>();item.put("file",name);item.put("exit",r.exit);
        item.put("timeout",r.timeout);item.put("truncated",r.truncated);item.put("bytes",output.length());
        item.put("sha256",hash(output));item.put("stderr",errors.toString("UTF-8"));records.add(item);
        return r;
    }
    private Result read(String name,String path,long cap) throws Exception {
        return run(name,"test -r "+quote(path)+" && cat "+quote(path),cap,12,false);
    }
    private static String text(File f) throws IOException { return new String(Files.readAllBytes(f.toPath()),StandardCharsets.UTF_8); }
    private static String hash(File f) throws Exception {
        MessageDigest md=MessageDigest.getInstance("SHA-256");byte[] b=new byte[65536];
        try (InputStream in=new FileInputStream(f)) { int n;while((n=in.read(b))!=-1)md.update(b,0,n); }
        StringBuilder s=new StringBuilder();for(byte v:md.digest())s.append(String.format("%02x",v&255));return s.toString();
    }
    private void header(String part,String slot,boolean images) throws Exception {
        String node="/dev/block/by-name/"+part+slot;
        run("boot/"+part+slot+".header","test -b "+quote(node)+" && dd if="+quote(node)+" bs=4096 count=1",4096,12,false);
        if (!images) return;
        int max=part.equals("lk") ? 32:128;
        // Shell size is checked before reading. No dd output partition exists.
        String c="p="+quote(node)+"; test -b \"$p\" || exit 2; n=$(blockdev --getsize64 \"$p\") || exit 3; "+
            "case \"$n\" in ''|*[!0-9]*) exit 4;; esac; test \"$n\" -gt 0 && test \"$n\" -le "+(max*1048576L)+" || exit 5; cat \"$p\"";
        run("boot/"+part+slot+".img",c,max*1048576L,40,false);
    }
    public static File collect(Context context,boolean images,Progress p) throws Exception {
        Collector c=new Collector(context,p);
        try { return c.capture(images); } finally { c.readers.shutdownNow(); }
    }
    private File capture(boolean images) throws Exception {
        report.put("schema","org.yukinoxnu.capture/1");report.put("captured_at_utc",new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss'Z'",Locale.ROOT) {{ setTimeZone(TimeZone.getTimeZone("UTC")); }}.format(new Date()));
        report.put("capture_stage","android-running; runtime display state is not bootloader register state");
        report.put("model",Build.MODEL);report.put("manufacturer",Build.MANUFACTURER);report.put("device",Build.DEVICE);report.put("hardware",Build.HARDWARE);
        report.put("sdk",Build.VERSION.SDK_INT);report.put("automatic_application",false);
        Result root=run("root.txt","/system/bin/id -u",4096,90,true);
        if (!root.ok() || !text(root.file).trim().equals("0")) throw new IOException("未获得 root。请在 Magisk / KernelSU / APatch 中授权本程序后重试。");
        String props="ro.product.device ro.product.model ro.product.board ro.board.platform ro.hardware ro.soc.model ro.soc.manufacturer ro.boot.slot_suffix ro.boot.slot ro.boot.hardware.sku ro.boot.hwversion ro.boot.product.hardware.sku ro.boot.lcm ro.boot.panel ro.boot.panel_name ro.build.fingerprint ro.vendor.build.fingerprint ro.boot.verifiedbootstate ro.boot.vbmeta.device_state";
        run("properties.txt","for p in "+props+"; do printf '%s=' \"$p\"; getprop \"$p\"; done",65536,12,false);
        Result slotResult=run("slot.txt","getprop ro.boot.slot_suffix",4096,12,false);
        String slot=text(slotResult.file).trim();
        if (slot.isEmpty()) {
            Result fallback=run("slot-fallback.txt","getprop ro.boot.slot",4096,12,false);
            String value=text(fallback.file).trim();if (value.equals("a") || value.equals("b")) slot="_"+value;
        }
        boolean validSlot=slot.equals("_a") || slot.equals("_b");
        report.put("active_slot",validSlot ? slot:"unknown; slot partitions skipped");
        Result fdt=read("live.dtb","/sys/firmware/fdt",8*1048576L);
        boolean parsed=false;
        if (fdt.ok() && fdt.file.length()>0) {
            try { report.put("fdt",Fdt.inspect(Files.readAllBytes(fdt.file.toPath())));parsed=true; }
            catch (IOException e) {report.put("fdt_error",e.getMessage());}
        }
        Result tag=read("chosen/atag,videolfb.bin","/sys/firmware/devicetree/base/chosen/atag,videolfb",4096);
        if (!tag.ok() || tag.file.length()==0) tag=read("chosen/atag,videolfb-proc.bin","/proc/device-tree/chosen/atag,videolfb",4096);
        if (tag.ok() && tag.file.length()>0) {
            try {report.put("bootloader_video",Fdt.videoTag(Files.readAllBytes(tag.file.toPath())));} catch(IOException e) {report.put("video_tag_error",e.getMessage());}
        }
        for (String key:new String[]{"atag,videolfb-fb_base_l","atag,videolfb-fb_base_h","atag,videolfb-vramSize"})
            read("chosen/"+key+".bin","/sys/firmware/devicetree/base/chosen/"+key,4096);
        run("device-tree.tar","if test -d /sys/firmware/devicetree/base; then tar -C /sys/firmware/devicetree/base -cf - .; elif test -d /proc/device-tree; then tar -C /proc/device-tree -cf - .; else exit 2; fi",16*1048576L,20,false);
        read("proc/cmdline.txt","/proc/cmdline",65536);read("proc/bootconfig.txt","/proc/bootconfig",262144);
        read("proc/iomem.txt","/proc/iomem",1048576);read("proc/meminfo.txt","/proc/meminfo",65536);
        run("kernel.txt","uname -a",65536,12,false);
        run("dmesg.txt","dmesg",8*1048576L,15,false);
        run("display-service.txt","dumpsys display",4*1048576L,15,false);
        run("surfaceflinger.txt","dumpsys SurfaceFlinger",4*1048576L,15,false);
        run("display-size.txt","wm size; wm density",65536,12,false);
        String sys="for d in /sys/class/graphics/fb* /sys/class/drm/card*-DSI-* /sys/class/mi_display/disp-DSI-*; do test -d \"$d\" || continue; for n in name virtual_size bits_per_pixel stride modes mode status enabled dpms panel_info panel_name panel_vendor; do f=\"$d/$n\"; if test -r \"$f\"; then printf '\\nPATH=%s\\n' \"$f\"; cat \"$f\"; fi; done; done";
        run("display-sysfs.txt",sys,1048576,15,false);
        run("drm-state.txt","for f in /sys/kernel/debug/dri/*/state; do test -r \"$f\" || continue; printf '\\nPATH=%s\\n' \"$f\"; cat \"$f\"; done",2*1048576L,15,false);
        run("pstore.tar","test -d /sys/fs/pstore && tar -C /sys/fs/pstore -cf - .",8*1048576L,15,false);
        if (validSlot) for (String part:new String[]{"boot","vendor_boot","init_boot","dtbo","lk"}) header(part,slot,images);
        report.put("fdt_parsed",parsed);report.put("full_boot_images_requested",images);
        report.put("artifacts",records);int failures=0;for(Map<String,Object> r:records)
            if (!r.get("exit").equals(0) || r.get("timeout").equals(true) || r.get("truncated").equals(true)) ++failures;
        report.put("unavailable_or_incomplete_artifacts",failures);
        report.put("use","Compare panel identity, DT resources and display state; review before changing devices/ or platform/. This package is not a flashable image.");
        File manifest=new File(dir,"adaptation.json");
        try (Writer out=new OutputStreamWriter(new FileOutputStream(manifest),StandardCharsets.UTF_8)) {out.write(new JSONObject(report).toString(2));}
        progress.update("正在生成适配包…");
        File zip=new File(dir.getParentFile(),"YukinoXNU-"+safe(Build.DEVICE)+"-"+dir.getName()+".zip");
        File partial=new File(zip.getPath()+".partial");
        try (ZipOutputStream out=new ZipOutputStream(new BufferedOutputStream(new FileOutputStream(partial)))) { zip(dir,dir,out); }
        if (!partial.renameTo(zip)) throw new IOException("发布采集包失败");
        progress.update("采集完成。缺失或受限项目："+failures+"；每项状态已记录。\n"+zip.getName());return zip;
    }
    private static String safe(String s) {return s.replaceAll("[^A-Za-z0-9_.-]","_");}
    private static void zip(File root,File current,ZipOutputStream out) throws IOException {
        File[] files=current.listFiles();if(files==null)throw new IOException("读取采集目录失败");Arrays.sort(files);
        byte[] b=new byte[65536];
        for(File f:files) {
            if(f.isDirectory()) {zip(root,f,out);continue;}
            String name=root.toPath().relativize(f.toPath()).toString();out.putNextEntry(new ZipEntry(name));
            try(InputStream in=new FileInputStream(f)) {int n;while((n=in.read(b))!=-1)out.write(b,0,n);}out.closeEntry();
        }
    }
}
