package com.nacho.cdzhades;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.view.Gravity;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.FileWriter;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Launcher CDZ Hades (Frente 4, rodada 1) — só a casca.
 *
 * Landscape fullscreen com a arte do professor, status do CHD/ISO em
 * /sdcard/CDZHades, seletor de driver (Sistema / RADV cc87fdf padrão /
 * RADV novo 1fb017b experimental) e alvo de 60 FPS indicado.
 *
 * O runtime recompilado ainda NÃO está integrado: o botão Jogar valida o
 * jogo, grava cdz-options.txt + log na pasta do jogo e avisa isso na tela,
 * sem fingir que abriu o jogo. A integração entra no ponto marcado
 * {@link #launchGame(File)} quando as outras frentes entregarem o nativo.
 */
public class MainActivity extends Activity {

    public static final String GAME_DIR = "/sdcard/CDZHades";
    public static final String OPTIONS_FILE = "cdz-options.txt";
    public static final String LOG_FILE = "cdz-launcher.txt";
    public static final int FPS_TARGET = 60;

    // Valores gravados em cdz-options.txt (driver=...). O nativo lê daqui.
    public static final String DRIVER_SYSTEM = "system";
    public static final String DRIVER_RADV_STABLE = "radv_cc87fdf"; // padrão/rollback
    public static final String DRIVER_RADV_NEW = "radv_1fb017b";    // experimental

    private static final String PREFS = "cdz_launcher";
    private static final String PREF_DRIVER = "driver";
    private static final String PREF_SCALE = "scale";
    private static final String PREF_FPS = "fps_limit";
    private static final String PREF_TEX = "tex_cap";
    private static final int GOLD = Color.rgb(0xE8, 0xC3, 0x6A);
    private static final int PANEL = Color.argb(0xC8, 0x0B, 0x0E, 0x1A);

    private TextView statusView;
    private Button playButton;
    private File foundGame;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(buildUi());
        hideSystemBars();
    }

    @Override
    protected void onResume() {
        super.onResume();
        hideSystemBars();
        refreshStatus();
    }

    // ---------------------------------------------------------------- UI

    private View buildUi() {
        FrameLayout root = new FrameLayout(this);

        // Arte do professor como fundo, cobrindo a tela deitada inteira.
        ImageView bg = new ImageView(this);
        bg.setImageResource(R.drawable.launcher_arte);
        bg.setScaleType(ImageView.ScaleType.CENTER_CROP);
        root.addView(bg, matchParent());

        // Gradiente escuro da esquerda pra direita + vinheta embaixo:
        // texto legível sem apagar a arte.
        View gradient = new View(this);
        gradient.setBackground(new GradientDrawable(
                GradientDrawable.Orientation.LEFT_RIGHT,
                new int[]{Color.argb(0xE6, 0x05, 0x06, 0x10),
                          Color.argb(0x66, 0x05, 0x06, 0x10),
                          Color.argb(0x00, 0x05, 0x06, 0x10)}));
        root.addView(gradient, matchParent());
        View bottom = new View(this);
        bottom.setBackground(new GradientDrawable(
                GradientDrawable.Orientation.BOTTOM_TOP,
                new int[]{Color.argb(0xCC, 0x05, 0x06, 0x10),
                          Color.argb(0x00, 0x05, 0x06, 0x10)}));
        root.addView(bottom, matchParent());

        LinearLayout columns = new LinearLayout(this);
        columns.setOrientation(LinearLayout.HORIZONTAL);
        columns.setPadding(dp(28), dp(20), dp(28), dp(20));
        root.addView(columns, matchParent());

        // Coluna esquerda: título, 60 FPS, status do CHD, Jogar.
        LinearLayout left = new LinearLayout(this);
        left.setOrientation(LinearLayout.VERTICAL);
        left.setGravity(Gravity.CENTER_VERTICAL);
        columns.addView(left, new LinearLayout.LayoutParams(
                0, LinearLayout.LayoutParams.MATCH_PARENT, 1.35f));

        left.addView(text("CAVALEIROS DO ZODÍACO", 13, GOLD, true));
        left.addView(text("The Hades", 44, Color.WHITE, true));
        left.addView(text("Recompilado para Android  •  60 FPS (modo 60 Hz)",
                15, Color.rgb(0xD8, 0xDE, 0xEA), false));

        statusView = text("", 14, Color.WHITE, false);
        statusView.setPadding(0, dp(18), dp(16), dp(14));
        left.addView(statusView);

        LinearLayout buttons = new LinearLayout(this);
        buttons.setOrientation(LinearLayout.HORIZONTAL);
        playButton = button("▶  JOGAR", true);
        playButton.setOnClickListener(v -> onPlayClicked());
        buttons.addView(playButton, new LinearLayout.LayoutParams(dp(190), dp(56)));
        Button rescan = button("Procurar de novo", false);
        rescan.setOnClickListener(v -> refreshStatus());
        LinearLayout.LayoutParams rp = new LinearLayout.LayoutParams(dp(170), dp(56));
        rp.setMarginStart(dp(12));
        buttons.addView(rescan, rp);
        left.addView(buttons);

        // Coluna direita: painel do driver GPU.
        LinearLayout right = new LinearLayout(this);
        right.setOrientation(LinearLayout.VERTICAL);
        right.setPadding(dp(18), dp(14), dp(18), dp(14));
        GradientDrawable panelBg = new GradientDrawable();
        panelBg.setColor(PANEL);
        panelBg.setCornerRadius(dp(16));
        panelBg.setStroke(dp(1), Color.argb(0x88, 0xE8, 0xC3, 0x6A));
        right.setBackground(panelBg);
        LinearLayout.LayoutParams rightLp = new LinearLayout.LayoutParams(
                0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        rightLp.gravity = Gravity.CENTER_VERTICAL;
        columns.addView(right, rightLp);

        right.addView(text("Driver GPU", 18, Color.WHITE, true));
        right.addView(text("Vale na próxima abertura do jogo.", 12,
                Color.rgb(0xB9, 0xC2, 0xD4), false));

        RadioGroup group = new RadioGroup(this);
        group.setPadding(0, dp(10), 0, 0);
        group.addView(driverOption(DRIVER_SYSTEM,
                "Sistema", "Driver que veio no aparelho"));
        group.addView(driverOption(DRIVER_RADV_STABLE,
                "RADV Xclipse cc87fdf  •  padrão", "Estável, recomendado"));
        group.addView(driverOption(DRIVER_RADV_NEW,
                "RADV novo 1fb017b  •  experimental",
                "Pode deixar cenário invisível; volte ao padrão se acontecer"));
        String saved = prefs().getString(PREF_DRIVER, DRIVER_RADV_STABLE);
        for (int i = 0; i < group.getChildCount(); i++) {
            RadioButton rb = (RadioButton) group.getChildAt(i);
            rb.setChecked(saved.equals(rb.getTag()));
        }
        group.setOnCheckedChangeListener((g, checkedId) -> {
            RadioButton rb = g.findViewById(checkedId);
            if (rb == null) return;
            prefs().edit().putString(PREF_DRIVER, (String) rb.getTag()).apply();
            writeOptionsAndLog("driver alterado para " + rb.getTag());
            Toast.makeText(this, "Driver salvo: " + rb.getText(),
                    Toast.LENGTH_SHORT).show();
        });
        LinearLayout opts = new LinearLayout(this);
        opts.setOrientation(LinearLayout.VERTICAL);
        opts.addView(group);
        opts.addView(text("Resolução interna", 16, Color.WHITE, true));
        opts.addView(text("2x recomendado p/ 60 cravado; 4x é o que oscilava", 12, Color.rgb(0xB9,0xC2,0xD4), false));
        opts.addView(choiceGroup(PREF_SCALE, 2, new int[]{1,2,3,4},
            new String[]{"1x nativa (leve)","2x (recomendado)","3x","4x (pesado)"}));
        opts.addView(text("Limitador de FPS", 16, Color.WHITE, true));
        opts.addView(text("60 é o ritmo do jogo; 90/120 acelera, 30 reduz", 12, Color.rgb(0xB9,0xC2,0xD4), false));
        opts.addView(choiceGroup(PREF_FPS, 60, new int[]{30,60,90,120},
            new String[]{"30 FPS","60 FPS (padrão)","90 FPS","120 FPS"}));
        CheckBox tex = new CheckBox(this);
        tex.setText("Reduzir texturas (amostragem simples, opcional)");
        tex.setTextColor(Color.WHITE); tex.setTextSize(14);
        tex.setChecked(prefs().getBoolean(PREF_TEX, false));
        tex.setOnCheckedChangeListener((b,v)->{prefs().edit().putBoolean(PREF_TEX,v).apply();
            writeOptionsAndLog("tex_cap="+v);});
        opts.addView(tex);
        ScrollView scroll = new ScrollView(this);
        scroll.addView(opts);
        right.addView(scroll);

        return root;
    }

    private RadioGroup choiceGroup(String pref, int def, int[] vals, String[] labels){
        RadioGroup g=new RadioGroup(this); int cur=prefs().getInt(pref,def);
        for(int i=0;i<vals.length;i++){ RadioButton rb=new RadioButton(this);
            rb.setTag(vals[i]); rb.setText(labels[i]); rb.setTextColor(Color.WHITE);
            rb.setTextSize(14); rb.setPadding(dp(6),dp(4),0,dp(4));
            rb.setChecked(cur==vals[i]); g.addView(rb); }
        g.setOnCheckedChangeListener((grp,id)->{ RadioButton rb=grp.findViewById(id);
            if(rb==null) return; prefs().edit().putInt(pref,(Integer)rb.getTag()).apply();
            writeOptionsAndLog(pref+"="+rb.getTag()); refreshStatus(); });
        return g;
    }
    private int currentScale(){ return prefs().getInt(PREF_SCALE,2); }
    private int currentFps(){ return prefs().getInt(PREF_FPS,60); }
    private boolean currentTexCap(){ return prefs().getBoolean(PREF_TEX,false); }
    private RadioButton driverOption(String value, String title, String subtitle) {
        RadioButton rb = new RadioButton(this);
        rb.setTag(value);
        rb.setText(title + "\n" + subtitle);
        rb.setTextColor(Color.WHITE);
        rb.setTextSize(14);
        rb.setPadding(dp(6), dp(8), 0, dp(8));
        return rb;
    }

    private TextView text(String s, int sp, int color, boolean bold) {
        TextView tv = new TextView(this);
        tv.setText(s);
        tv.setTextSize(sp);
        tv.setTextColor(color);
        if (bold) tv.setTypeface(Typeface.DEFAULT_BOLD);
        return tv;
    }

    private Button button(String s, boolean primary) {
        Button b = new Button(this);
        b.setText(s);
        b.setTextSize(primary ? 18 : 14);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        GradientDrawable bg = new GradientDrawable();
        bg.setCornerRadius(dp(14));
        if (primary) {
            bg.setColor(GOLD);
            b.setTextColor(Color.rgb(0x1A, 0x14, 0x05));
        } else {
            bg.setColor(Color.argb(0x99, 0x10, 0x14, 0x22));
            bg.setStroke(dp(1), GOLD);
            b.setTextColor(Color.WHITE);
        }
        b.setBackground(bg);
        return b;
    }

    private FrameLayout.LayoutParams matchParent() {
        return new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT);
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }

    private void hideSystemBars() {
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController c = getWindow().getInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
                c.setSystemBarsBehavior(
                        WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_FULLSCREEN
                            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                            | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        }
    }

    // ------------------------------------------------------- CHD / status

    private boolean hasFileAccess() {
        if (Build.VERSION.SDK_INT >= 30) return Environment.isExternalStorageManager();
        return checkSelfPermission(android.Manifest.permission.READ_EXTERNAL_STORAGE)
                == android.content.pm.PackageManager.PERMISSION_GRANTED;
    }

    private void refreshStatus() {
        if (!hasFileAccess()) {
            foundGame = null;
            statusView.setText("Falta permissão de arquivos para ler " + GAME_DIR
                    + ".\nToque em Jogar para liberar.");
            playButton.setText("Liberar arquivos");
            return;
        }
        File dir = new File(GAME_DIR);
        //noinspection ResultOfMethodCallIgnored
        dir.mkdirs();
        foundGame = findGame(dir, 2);
        playButton.setText("▶  JOGAR");
        if (foundGame != null) {
            statusView.setText("✓ Jogo encontrado: " + foundGame.getName()
                    + " (" + humanSize(foundGame.length()) + ")\n"
                    + "Driver: " + driverLabel(currentDriver())
                    + "  •  " + currentScale() + "x  •  " + currentFps() + " FPS"
                    + (currentTexCap() ? "  •  texturas reduzidas" : ""));
        } else {
            statusView.setText("Jogo não encontrado em " + GAME_DIR + ".\n"
                    + "Coloque o CHD (ou ISO) do The Hades solto nessa pasta "
                    + "e toque em \"Procurar de novo\".");
        }
    }

    /** CHD primeiro (formato do professor), depois ISO; raiz e subpastas.
     *  Com EU e BR na mesma pasta, o BR (dublagem) ganha: é o que ele quer jogar. */
    private File findGame(File dir, int depth) {
        List<File> candidates = new ArrayList<>();
        collect(dir, depth, candidates);
        File chd = null, iso = null;
        for (File f : candidates) {
            String n = f.getName().toLowerCase(Locale.ROOT);
            boolean br = n.contains("brasil") || n.contains("dublad") || n.contains("(br")
                    || n.contains(" pt-br") || n.contains("_br") || n.contains("-br");
            if (n.endsWith(".chd")) {
                if (br) return f;
                if (chd == null) chd = f;
            } else if (n.endsWith(".iso")) {
                if (br && chd == null) iso = f;
                else if (iso == null) iso = f;
            }
        }
        return chd != null ? chd : iso;
    }

    private void collect(File dir, int depth, List<File> out) {
        File[] files = dir.listFiles();
        if (files == null) return;
        for (File f : files) {
            if (f.isDirectory()) {
                if (depth > 0) collect(f, depth - 1, out);
            } else {
                String n = f.getName().toLowerCase(Locale.ROOT);
                if (n.endsWith(".chd") || n.endsWith(".iso")) out.add(f);
            }
        }
    }

    private String humanSize(long bytes) {
        if (bytes >= 1L << 30) return String.format(Locale.ROOT, "%.2f GB", bytes / (double) (1L << 30));
        if (bytes >= 1L << 20) return String.format(Locale.ROOT, "%.0f MB", bytes / (double) (1L << 20));
        return bytes + " B";
    }

    // ------------------------------------------------------------- Jogar

    private void onPlayClicked() {
        if (!hasFileAccess()) {
            requestFileAccess();
            return;
        }
        refreshStatus();
        if (foundGame == null) {
            new AlertDialog.Builder(this)
                    .setTitle("Jogo não encontrado")
                    .setMessage("Procurei CHD/ISO em " + GAME_DIR
                            + " (e subpastas) e não achei.\n\nColoque o arquivo "
                            + "do jogo nessa pasta e toque em \"Procurar de novo\".")
                    .setPositiveButton("Entendi", null)
                    .show();
            return;
        }
        writeOptionsAndLog("Jogar: " + foundGame.getAbsolutePath());
        launchGame(foundGame);
    }

    /**
     * PONTO DE INTEGRAÇÃO do runtime (frentes do nativo): aqui entra a
     * abertura da Activity/SDL do recompilado passando game_path, driver e
     * fps_target de cdz-options.txt. Nesta rodada o nativo não existe ainda,
     * então avisamos em vez de fingir.
     */
    private void launchGame(File game) {
        android.content.Intent i = new android.content.Intent(this, GameActivity.class);
        startActivity(i);
    }

    private void requestFileAccess() {
        if (Build.VERSION.SDK_INT >= 30) {
            try {
                Intent i = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + getPackageName()));
                startActivity(i);
                return;
            } catch (Exception ignored) {
                // cai no pedido genérico abaixo
            }
            startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
        } else {
            requestPermissions(new String[]{
                    android.Manifest.permission.READ_EXTERNAL_STORAGE}, 1);
        }
    }

    // --------------------------------------------------- opções + log

    private SharedPreferences prefs() {
        return getSharedPreferences(PREFS, MODE_PRIVATE);
    }

    private String currentDriver() {
        return prefs().getString(PREF_DRIVER, DRIVER_RADV_STABLE);
    }

    private String driverLabel(String value) {
        switch (value) {
            case DRIVER_SYSTEM: return "Sistema";
            case DRIVER_RADV_NEW: return "RADV novo 1fb017b (experimental)";
            default: return "RADV Xclipse cc87fdf (padrão)";
        }
    }

    /** Grava cdz-options.txt (lido pelo nativo) e anexa linha no log. */
    private void writeOptionsAndLog(String event) {
        if (!hasFileAccess()) return;
        File dir = new File(GAME_DIR);
        //noinspection ResultOfMethodCallIgnored
        dir.mkdirs();
        String options = "# CDZ Hades — opcoes do launcher\n"
                + "driver=" + currentDriver() + "\n"
                + "fps_target=" + currentFps() + "\n"
                + "fps_limit=" + currentFps() + "\n"
                + "scale=" + currentScale() + "\n"
                + "tex_cap=" + (currentTexCap() ? 1 : 0) + "\n"
                + "refresh_hz=" + currentFps() + "\n"
                + "game_dir=" + GAME_DIR + "\n"
                + "game_path=" + (foundGame != null ? foundGame.getAbsolutePath() : "") + "\n";
        try (FileWriter w = new FileWriter(new File(dir, OPTIONS_FILE))) {
            w.write(options);
        } catch (IOException ignored) {
            // sem permissão/pasta: status na tela já mostra o problema
        }
        try (FileWriter w = new FileWriter(new File(dir, LOG_FILE), true)) {
            w.write(System.currentTimeMillis() + " " + event
                    + " driver=" + currentDriver() + " fps_limit=" + currentFps()
                    + " scale=" + currentScale() + " tex_cap=" + (currentTexCap()?1:0) + "\n");
        } catch (IOException ignored) {
        }
    }
}
