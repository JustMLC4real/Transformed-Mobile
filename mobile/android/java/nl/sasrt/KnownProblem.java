package nl.sasrt;

import java.util.ArrayList;
import java.util.List;
import nl.sasrt.common.Words;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** A problem that some devices have and that was reported already, from known_problems.json in the app's page on GitHub. */
final class KnownProblem {
  /** The number of its report. */
  final int issue;
  final String what;

  private KnownProblem(JSONObject problem) throws JSONException {
    issue = problem.getInt("issue");
    JSONObject texts = problem.getJSONObject("what");
    what = texts.optString(Words.CODES[Words.now()], texts.getString(Words.CODES[Words.ENGLISH]));
  }

  /** Those of a device: each piece of text that such a problem has as its device is in the driver's own name. */
  static List<KnownProblem> of(String driver, String list) throws JSONException {
    List<KnownProblem> found = new ArrayList<>();
    JSONArray all = new JSONArray(list);
    for (int i = 0; i < all.length(); i++) {
      JSONObject problem = all.getJSONObject(i);
      JSONArray pieces = problem.getJSONArray("device");
      boolean isHere = pieces.length() > 0;
      for (int j = 0; j < pieces.length(); j++) {
        isHere &= driver.contains(pieces.getString(j));
      }
      if (isHere) {
        found.add(new KnownProblem(problem));
      }
    }
    return found;
  }
}
