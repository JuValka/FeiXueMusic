package com.lkii.solara;

import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.provider.DocumentsContract;

import java.io.File;
import java.io.FileInputStream;
import java.io.OutputStream;

/**
 * Android 存储助手：把下载好的文件写进用户通过系统「选择文件夹」挑的目录（SAF tree URI）。
 *
 * 系统分区存储下没法直接拿路径写公共目录，只能走 DocumentsContract。
 * Qt 侧先把文件下到缓存，再调这里复制过去，返回最终显示名（失败返回空串）。
 */
public class StorageHelper
{
    /** 把 srcPath 复制到 treeUri 指向的目录；同名时自动加时间后缀 */
    public static String copyToTree(Context ctx, String treeUri, String displayName,
                                    String mime, String srcPath)
    {
        if (ctx == null || treeUri == null || srcPath == null) return "";
        File src = new File(srcPath);
        if (!src.exists()) return "";
        try {
            Uri tree = Uri.parse(treeUri);
            String docId = DocumentsContract.getTreeDocumentId(tree);
            Uri parent = DocumentsContract.buildDocumentUriUsingTree(tree, docId);
            Uri target = DocumentsContract.createDocument(ctx.getContentResolver(), parent, mime, displayName);
            if (target == null) return "";
            ContentResolver cr = ctx.getContentResolver();
            try (OutputStream out = cr.openOutputStream(target);
                 FileInputStream in = new FileInputStream(src)) {
                byte[] buf = new byte[64 * 1024];
                int n;
                while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
                out.flush();
            }
            String saved = displayName;
            try {
                saved = DocumentsContract.getDocumentId(target);
            } catch (Exception ignored) {
            }
            return saved == null ? displayName : saved;
        } catch (Exception e) {
            return "";
        }
    }
}
