package com.dimobox.hrrecomp;

import java.io.*;
import java.nio.*;
import java.nio.file.*;
import java.util.Base64;

/** A private per-installation copy. Never edit the original, mods, or a foreign overlay. */
final class MenuGlass {
    static final String STOCK="1af1f512249fed8e81d343f7fb4cc5746885f6e7825727e9bf9b5d546f3b1299";
    static final String FIXED="66fe4ee1a17cd901f13c26ec3f333ac5c50e8cdb3c351d1232a990e27c152753";
    private static final String NAME="pc_arch_scripts.bin";

    static synchronized String prepare(File game,File data,boolean enabled) throws IOException {
        Path parent=data.toPath().resolve("Overlay");
        Path dest=parent.resolve(NAME);
        File original=new File(game,NAME);
        if (Files.isSymbolicLink(parent)) return "external-overlay";
        boolean active=Files.exists(dest,LinkOption.NOFOLLOW_LINKS);
        if (active && (!Files.isRegularFile(dest,LinkOption.NOFOLLOW_LINKS)
            || Files.size(dest)!=29696201 || !FIXED.equals(GameFiles.sha256(dest.toFile()))))
            return "custom-scripts";
        boolean supported=enabled && original.length()==29696382 && STOCK.equals(GameFiles.sha256(original));
        if (!supported) {
            if (active) Files.delete(dest);
            return enabled?"different-archive":"disabled";
        }
        if (active) return "cached";
        Files.createDirectories(parent);
        Path tmp=Files.createTempFile(parent,"menu-",".tmp");
        try {
            build(original,tmp);
            if(!FIXED.equals(GameFiles.sha256(tmp.toFile()))) throw new IOException("Menu script archive checksum mismatch");
            Files.move(tmp,dest);
            return "ready";
        } finally { Files.deleteIfExists(tmp); }
    }

    private static void build(File original,Path tmp) throws IOException {
        byte[] directory=new byte[MenuDelta.HEADER];
        byte[] work=new byte[65536];
        ByteBuffer table=ByteBuffer.wrap(directory).order(ByteOrder.LITTLE_ENDIAN);
        try (RandomAccessFile in=new RandomAccessFile(original,"r");
             RandomAccessFile out=new RandomAccessFile(tmp.toFile(),"rw")) {
            in.readFully(directory);
            out.seek(directory.length);
            int next=0, pos=4;
            long delta=0;
            int entries=table.getInt(0);
            for (int i=0;i<entries;i++) {
                int n=table.getInt(pos);
                if (n<1 || n>4096 || pos+n+28>directory.length) throw new IOException("Menu directory");
                pos+=4+n;
                long offset=table.getLong(pos+8);
                table.putLong(pos+8,offset+delta);
                if (next<MenuDelta.RECORDS.length && pos==MenuDelta.RECORDS[next]) {
                    byte[] replacement=Base64.getDecoder().decode(MenuDelta.CHUNKS[next<6?next:next-3]);
                    int size=table.getInt(pos+4);
                    long start=directory.length+offset;
                    if(size<=0 || start<in.getFilePointer() || start>in.length()-size)
                        throw new IOException("Menu script offset");
                    copy(in,out,work,start);
                    in.seek(start+size);
                    out.write(replacement);
                    table.putInt(pos+4,replacement.length);
                    delta+=replacement.length-size;
                    next++;
                }
                pos+=24;
            }
            if(next!=9 || pos+4!=directory.length) throw new IOException("Menu archive layout");
            copy(in,out,work,in.length());
            out.seek(0);
            out.write(directory);
            out.getFD().sync();
        }
    }

    private static void copy(RandomAccessFile from,RandomAccessFile to,byte[] buf,long end) throws IOException {
        while (from.getFilePointer()<end) {
            int n=(int)Math.min(buf.length,end-from.getFilePointer());
            from.readFully(buf,0,n);
            to.write(buf,0,n);
        }
    }
}
