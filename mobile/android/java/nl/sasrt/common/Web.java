package nl.sasrt.common;

import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;

/** What the app reads from its page on GitHub. Nothing about the player or the phone is sent. */
public final class Web {
  private static final int LONGEST_PAGE = 1 << 20;

  private Web() {}

  public static HttpURLConnection connect(String url) throws IOException {
    return connect(url, 0);
  }

  /** For what comes after the first so many bytes. */
  public static HttpURLConnection connect(String url, long start) throws IOException {
    HttpURLConnection connection = (HttpURLConnection) new URL(url).openConnection();
    connection.setConnectTimeout(8000);
    connection.setReadTimeout(20000);
    connection.setRequestProperty("User-Agent", "SASRT");
    connection.setRequestProperty("Accept", "application/vnd.github+json, application/octet-stream");
    if (start > 0) {
      connection.setRequestProperty("Range", "bytes=" + start + "-");
    }
    int code = connection.getResponseCode();
    if (code != (start > 0 ? HttpURLConnection.HTTP_PARTIAL : HttpURLConnection.HTTP_OK)) {
      connection.disconnect();
      throw new IOException("HTTP " + code);
    }
    return connection;
  }

  public static String read(String url) throws IOException {
    try (InputStream in = connect(url).getInputStream()) {
      return new String(Bytes.read(in, LONGEST_PAGE), StandardCharsets.UTF_8);
    }
  }
}
