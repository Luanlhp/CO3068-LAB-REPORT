#!/usr/bin/env python3
"""Build report.pdf (and report.tex) from results_omp.csv and machine_omp.txt written by bench.sh.
Needs pdflatex with Vietnamese support (texlive-lang-other, texlive-latex-extra).
Usage: python3 report/make_report.py [--github URL]
"""
import argparse, collections, csv, pathlib, shutil, statistics, subprocess, tempfile, textwrap

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
ap = argparse.ArgumentParser()
ap.add_argument("--name", default="Trần Ngọc Luân")
ap.add_argument("--id", default="2411980")
ap.add_argument("--lecturer", default="Lê Quốc Huy")
ap.add_argument("--klass", default="L01")
ap.add_argument("--github", default="")
ap.add_argument("--results", default=str(ROOT / "results_omp.csv"))
ap.add_argument("--machine", default=str(ROOT / "machine_omp.txt"))
args = ap.parse_args()

def esc(s):
    for a, b in (("\\", r"\textbackslash{}"), ("&", r"\&"), ("%", r"\%"), ("#", r"\#"), ("_", r"\_"), ("$", r"\$")):
        s = s.replace(a, b)
    return s

def num(x, d=3):
    return f"{x:.{d}f}"

info = dict(l.strip().split("=", 1) for l in open(args.machine) if "=" in l)
n, ITERS, cores = int(info["n"]), int(info["iters"]), int(info["cores"])
data = collections.defaultdict(dict)            # (version, threads) -> {run: seconds}
identical = True
for r in csv.DictReader(open(args.results)):
    data[(r["version"], int(r["threads"]))][int(r["run"])] = float(r["seconds"])
    identical &= r["identical"] == "yes"
seq = data[("seq", 1)]
run_ids = sorted(seq)
mean = {k: statistics.mean(v.values()) for k, v in data.items()}
T1 = mean[("seq", 1)]
VERS = ["par1", "par2", "par3"]
PAR = {"par1": "Par1", "par2": "Par2", "par3": "Par3"}
threads = sorted({t for v, t in data if v != "seq"})

def snippet(start, stop):
    text = (ROOT / "src" / "conv.cpp").read_text()
    a = text.index(start)
    a = text.rfind("\n", 0, a) + 1
    b = text.index(stop, a)
    b = text.rfind("\n", 0, b) + 1
    return textwrap.dedent(text[a:b]).rstrip()

def code(*parts):
    return "\\begin{codebox}\n" + "\n\n".join(parts) + "\n\\end{codebox}\n"

rows = []
for t in threads:
    block = []
    for i, run in enumerate(run_ids):
        label = str(t) if i == len(run_ids) // 2 else ""
        vals = [seq[run]] + [data[(v, t)][run] for v in VERS]
        block.append(f"{label} & {run} & " + " & ".join(num(x, 4) for x in vals) + r" \\* \cline{2-6}")
    means = [T1] + [mean[(v, t)] for v in VERS]
    block.append(" & Trung Bình & " + " & ".join(num(x, 4) for x in means) + r" \\ \hline")
    rows.append("\n".join(block))
result_rows = "\n".join(rows)

speed_rows = "\n".join(
    f"{t} & " + " & ".join(f"{T1 / mean[(v, t)]:.2f} ({100 * T1 / mean[(v, t)] / t:.0f}\\%)" for v in VERS) + r" \\ \hline"
    for t in threads)
scale_rows = "\n".join(
    f"{t} & " + " & ".join(f"{mean[(v, threads[0])] / mean[(v, t)]:.2f}" for v in VERS) + r" \\ \hline"
    for t in threads)

# ---- evaluation text derived from the measurements ----
tmax = threads[-1]
(bv, bt) = min((k for k in mean if k[0] != "seq"), key=mean.get)
ev = []
ev.append(f"Chương trình tuần tự mất trung bình {num(T1, 2)} s cho {ITERS} lần lặp. Cấu hình song song nhanh nhất là "
          f"{PAR[bv]} với {bt} thread: {num(mean[(bv, bt)], 2)} s, tức speedup {T1 / mean[(bv, bt)]:.2f} so với bản tuần tự.")
p1 = mean[("par1", 1)] if ("par1", 1) in mean else None
if p1:
    if p1 > T1 * 1.05:
        ev.append(f"Với 1 thread, Par1 ({num(p1, 2)} s) chậm hơn bản tuần tự ({num(T1, 2)} s). Nguyên nhân nhiều khả năng là mệnh đề "
                  "\\texttt{collapse(2)} biến hai vòng lặp thành một vòng lặp phẳng và phải tính lại chỉ số $i$, $j$ bằng phép chia và "
                  "lấy dư ở mỗi vòng, đồng thời làm trình biên dịch khó tối ưu vòng lặp trong. Par1 chỉ có lợi khi số thread đủ lớn "
                  "để bù chi phí này.")
    else:
        ev.append(f"Với 1 thread, Par1 ({num(p1, 2)} s) gần bằng bản tuần tự ({num(T1, 2)} s), nên chi phí của OpenMP là nhỏ.")
    ev.append(f"Par1 giữ nguyên thuật toán nên tính toán là chủ đạo và nó mở rộng tốt theo số thread: từ 1 lên {tmax} thread "
              f"thời gian giảm {mean[('par1', 1)] / mean[('par1', tmax)]:.2f} lần.")
if ("par2", 1) in mean:
    g = T1 / mean[("par2", 1)]
    ev.append(f"Par2 và Par3 loại bỏ các phép kiểm tra biên (dùng viền 30 có sẵn) và cho phép SIMD. Chỉ với 1 thread, Par2 "
              f"đã nhanh hơn bản tuần tự {g:.2f} lần, nghĩa là một phần speedup của Par2, Par3 đến từ tối ưu thuật toán chứ không "
              "chỉ từ song song hóa. Để so sánh công bằng giữa các thread, cột ``scale'' bên dưới lấy mỗi phiên bản chia cho chính nó "
              "ở số thread nhỏ nhất.")
sat = []
for v in ("par2", "par3"):
    if len(threads) >= 3:
        t_prev = threads[-2]
        if mean[(v, tmax)] > 0.85 * mean[(v, t_prev)]:
            sat.append(PAR[v])
if sat:
    ev.append(f"Từ {threads[-2]} lên {tmax} thread, {' và '.join(sat)} gần như không nhanh thêm. Mỗi lần lặp chỉ thực hiện khoảng "
              "17 phép tính dấu phẩy động cho mỗi 16--24 byte bộ nhớ truyền qua, nên chương trình bị giới hạn bởi băng thông bộ nhớ "
              "(memory-bound) chứ không phải bởi số nhân, phù hợp với phân tích lý thuyết ở mục 1.3.")
diffs = []
for t in threads:
    a = data[("par2", t)].values(); b = data[("par3", t)].values()
    diffs.append((t, mean[("par3", t)] - mean[("par2", t)], min(a) <= max(b) and min(b) <= max(a)))
if all(o for _, _, o in diffs):
    ev.append("Giữa Par2 (chia theo hàng, lịch static) và Par3 (chia theo ô, lịch dynamic), khoảng thời gian của các lần đo ở mọi "
              "số thread đều chồng lên nhau, nên chưa thể kết luận bản nào tốt hơn.")
else:
    better = ", ".join(f"{t} thread: {'Par2' if d > 0 else 'Par3'} nhanh hơn {abs(d) * 1000:.0f} ms" for t, d, o in diffs if not o)
    ev.append(f"Giữa Par2 và Par3, các trường hợp phân biệt được (khoảng đo không chồng nhau) là {better}. "
              "Khối lượng việc mỗi hàng đều như nhau nên lịch static không bị mất cân bằng; lịch dynamic chỉ thêm chi phí cấp phát ô.")
ev.append(f"Máy đo có {cores} luồng phần cứng. Cột Seq dùng chung {len(run_ids)} lần đo tuần tự cho mọi số thread, nên thời gian "
          "dao động giữa các lần đo ảnh hưởng đến speedup một cách đáng kể (xem khoảng min/max trong bảng).")
ev.append("Tất cả ma trận kết quả của các bản song song đều \\textbf{trùng từng bit} với bản tuần tự (so bằng \\texttt{memcmp} sau "
          "mỗi lần chạy), nên không mất độ chính xác." if identical else
          "\\textbf{Cảnh báo: có ít nhất một kết quả song song khác với bản tuần tự.}")

src_desc = ("ma trận tự sinh để kiểm thử (nhiệt độ nền 30$^\\circ$C, đỉnh nhiệt ở tâm)" if info["input"] == "synthetic"
            else r"ma trận trong file \texttt{" + esc(info["input"]) + "}")
github = r"\url{" + args.github + "}" if args.github else r"\textcolor{red}{[Điền link GitHub của bạn vào đây]}"
cells = n * n
flops = 17 * cells * ITERS

tex = r"""\documentclass[12pt,a4paper,twoside]{article}
\usepackage[utf8]{vietnam}
\usepackage[a4paper,left=25mm,right=25mm,top=35mm,bottom=28mm,headheight=34pt,headsep=8mm]{geometry}
\usepackage{graphicx,tikz,fancyhdr,amsmath,array,longtable,xcolor,url}
\usepackage[most]{tcolorbox}
\tcbuselibrary{listings,breakable}
\usepackage[hidelinks]{hyperref}
\definecolor{frameblue}{HTML}{0000B0}
\definecolor{boxnavy}{HTML}{000050}
\newtcblisting{codebox}{breakable,enhanced,colback=white,colframe=boxnavy,boxrule=0.8pt,arc=3mm,
  listing only,left=2mm,right=2mm,
  listing options={language=C++,basicstyle=\ttfamily\footnotesize,breaklines=true,columns=fullflexible,
  keepspaces=true,showstringspaces=false,tabsize=4}}
\newcommand{\school}{\ttfamily\small TRƯỜNG ĐẠI HỌC BÁCH KHOA\\KHOA KHOA HỌC VÀ KỸ THUẬT MÁY TÍNH}
\newcommand{\minilogo}{\raisebox{-2mm}{\includegraphics[height=9mm]{logo.png}}}
\pagestyle{fancy}\fancyhf{}
\fancyhead[LE]{\minilogo\hspace{3mm}\shortstack[l]{\school}}
\fancyhead[RO]{\shortstack[r]{\school}\hspace{3mm}\minilogo}
\fancyfoot[C]{\thepage}
\setlength{\parindent}{0pt}\setlength{\parskip}{4pt}
\renewcommand{\arraystretch}{1.3}
\begin{document}
\begin{titlepage}
\begin{tikzpicture}[remember picture,overlay,x=0.22752mm,y=-0.22724mm,shift={(current page.north west)}]
  \draw[frameblue,line width=2mm] (79,79) rectangle (845,1228);
  \draw[blue,line width=0.3pt] (62,97) rectangle (862,1210);
  \draw[blue,line width=0.3pt] (97,62) rectangle (827,1245);
  \foreach \x/\y in {66/66,832/66,66/1215,832/1215} \draw[blue,line width=0.3pt] (\x,\y) rectangle +(26,26);
\end{tikzpicture}\par
\centering
\vspace*{-8mm}
ĐẠI HỌC QUỐC GIA THÀNH PHỐ HỒ CHÍ MINH\\[3mm]
TRƯỜNG ĐẠI HỌC BÁCH KHOA\\[3mm]
KHOA KHOA HỌC VÀ KỸ THUẬT MÁY TÍNH\\[14mm]
\includegraphics[width=42mm]{logo.png}\\[14mm]
{\Large\bfseries MÔN HỌC: TÍNH TOÁN SONG SONG (TN)\\[1mm](CO3068)\par}
\vspace{8mm}\rule{0.9\textwidth}{0.4pt}\\[9mm]
{\LARGE\bfseries Báo cáo lab 1}\\[7mm]
\rule{0.9\textwidth}{0.4pt}\\[14mm]
\hspace*{10mm}\begin{tabular}{r@{\hspace{4mm}}l}
Giảng viên hướng dẫn: & @LECTURER@\\
Lớp: & @CLASS@\\
Sinh viên: & @NAME@\\
MSSV: & @ID@\\
\end{tabular}
\vfill
THÁNG 12 NĂM 2026\par
\vspace*{2mm}
\end{titlepage}
\setcounter{page}{2}
\tableofcontents
\newpage

\section{Mô tả giải thuật}
Bài toán mô phỏng sự khuếch tán nhiệt bằng cách áp dụng lặp lại phép tích chập 2D với nhân
$K = \begin{pmatrix}0.05 & 0.1 & 0.05\\ 0.1 & 0.4 & 0.1\\ 0.05 & 0.1 & 0.05\end{pmatrix}$ lên ma trận nhiệt độ
$@N@ \times @N@$ (kiểu \texttt{double}), stride bằng 1 và \emph{ma trận đầu ra có cùng kích thước ma trận đầu vào}.
Ô nằm ngoài biên được thay bằng \texttt{PADDING\_VALUE} = 30. Kết quả của lần lặp này là đầu vào của lần lặp sau, tổng cộng
@ITERS@ lần lặp. Vì nhân đối xứng nên tích chập và tương quan (correlation) cho cùng kết quả.
Dữ liệu: @SRC@.

\subsection{Sequential convolution}
Chương trình tuần tự gọi \texttt{compute\_cell()} cho từng ô. Với mỗi ô lân cận, hàm kiểm tra xem nó có nằm ngoài ma
trận không; nếu có thì dùng \texttt{PADDING\_VALUE}. Sau mỗi lần lặp, hai ma trận (hiện tại và kế tiếp) được hoán đổi con trỏ,
không sao chép dữ liệu. Chi phí là $\Theta(9 n^2 I)$ với $n$ là kích thước ma trận và $I$ là số lần lặp. Thời gian đo chỉ
gồm các lần lặp, không gồm đọc file.
@CODE_SEQ@

\subsection{Parallel convolution}
Có ba phiên bản song song OpenMP. Cả ba tính cùng một công thức với cùng thứ tự cộng, và các ô trong một lần lặp độc lập
với nhau (chỉ đọc ma trận cũ, ghi ma trận mới), nên không cần \texttt{atomic} hay \texttt{critical}; chỉ cần một rào cản
(barrier) giữa hai lần lặp.

\textbf{Par1.} Giữ nguyên \texttt{compute\_cell()} nhưng chia hai vòng lặp ngoài cùng bằng
\texttt{collapse(2)} với \texttt{schedule(static)}. Mỗi lần lặp tạo một vùng song song mới.
@CODE_P1@

\textbf{Par2.} Ma trận được đặt trong mảng có viền 30 dày 1 ô, nên vòng lặp trong không cần kiểm tra biên và được vector
hóa bằng \texttt{\#pragma omp simd}. Các hàng được chia đều theo \texttt{schedule(static)}. Chỉ có một vùng song song cho tất
cả các lần lặp; \texttt{omp for} có barrier ngầm ở cuối mỗi lần lặp.
@CODE_P2@

\textbf{Par3.} Giống Par2 về cách tính nhưng ma trận được chia thành các ô (tile) $@TH@ \times @TW@$ và phân phối bằng
\texttt{schedule(dynamic)} với \texttt{collapse(2)}; thread nào xong trước sẽ lấy ô kế tiếp.
@CODE_P3@

\textbf{Về độ chính xác.} Tổng 9 số hạng luôn được cộng theo cùng thứ tự, mã được biên dịch với \texttt{-ffp-contract=off} và
không dùng \texttt{-ffast-math}, nên các bản song song cho kết quả giống hệt bản tuần tự từng bit.

\subsection{Phân tích lý thuyết}
Gọi $C = n^2$ là số ô ($C = @CELLS@$), $I$ là số lần lặp. Mỗi ô cần 9 phép nhân và 8 phép cộng, tức 17 phép tính dấu phẩy
động, nên tổng khối lượng là $W = 17\,C\,I \approx @FLOPS@$ GFLOP.
\begin{itemize}
\item \textbf{Bản tuần tự và Par1 (nhiều lệnh, tính toán là chủ đạo).} Mỗi ô lân cận cần khoảng 4 phép so sánh biên, 1 phép chọn và
  tính chỉ số, nên số lệnh trên mỗi ô gấp nhiều lần số phép tính thật sự. Thời gian bị giới hạn bởi tốc độ lệnh của nhân
  CPU, vì vậy có thể mở rộng gần tuyến tính theo số nhân vật lý: $T_p \approx T_1/p + I\cdot T_{sync}$, với $T_{sync}$ là
  chi phí tạo vùng song song và barrier (cỡ vài chục $\mu$s, không đáng kể so với thời gian mỗi lần lặp).
\item \textbf{Par2, Par3 (ít lệnh, băng thông bộ nhớ là chủ đạo).} Nếu các hàng lân cận được giữ trong cache thì mỗi ô chỉ cần
  đọc 8 byte và ghi 8 byte (thêm 8 byte nếu cache phải nạp dòng trước khi ghi), tức 16--24 byte. Cường độ số học
  khoảng $17/24 \approx 0.7$ đến $17/16 \approx 1.1$ FLOP/byte, thấp hơn nhiều so với mức cần để CPU chạy hết công suất tính.
  Lưu lượng tối thiểu là $16\,C\,I \approx @TRAFFIC@$ GB, nên thời gian không thể thấp hơn $T_{mem} \approx
  @TRAFFIC@\,\text{GB}/B$ với $B$ là băng thông bộ nhớ hiệu dụng (ví dụ $B = 40$ GB/s cho $\approx @TMEM@$ s). Khi vài thread đã
  dùng hết băng thông $B$ thì thêm thread không làm nhanh hơn; đây là lý do speedup của Par2, Par3 bão hòa.
\item \textbf{Định luật Amdahl.} Phần tuần tự của chương trình nhỏ (chỉ có việc hoán đổi con trỏ). Giới hạn thực tế của speedup
  không phải phần tuần tự mà là số nhân vật lý (với Par1) và băng thông bộ nhớ (với Par2, Par3). Các luồng
  hyper-threading chia sẻ cùng một nhân nên không cho speedup gấp đôi.
\item \textbf{Lịch phân chia.} Mọi hàng, mọi ô có khối lượng việc như nhau (không có nhánh phụ thuộc dữ liệu),
  nên \texttt{static} không bị mất cân bằng và có chi phí lập lịch thấp nhất. \texttt{dynamic} (Par3) chỉ có lợi khi khối lượng
  việc không đều; ở đây nó chỉ thêm chi phí lấy ô mới, bù lại ô nhỏ giúp dữ liệu vừa bộ nhớ đệm.
\item \textbf{Hiệu ứng của \texttt{collapse(2)}.} Với 16 triệu phần tử, việc gộp vòng lặp không cải thiện cân bằng tải (đã đủ lớn
  để chia $4000$ hàng cho vài chục thread) mà chỉ tăng chi phí tính lại chỉ số, như phân tích ở mục đánh giá.
\end{itemize}

\section{Kết quả mô phỏng và đánh giá}
\subsection{Kết quả}
Seq là thời gian chạy tuần tự; Par1, Par2, Par3 là thời gian của ba phiên bản song song (đơn vị: giây, cho @ITERS@ lần lặp trên
ma trận $@N@ \times @N@$, không gồm đọc file). Cột Seq dùng chung @RUNS@ lần đo tuần tự cho mọi số thread.
Môi trường đo: @CPU@, @CORES@ luồng phần cứng; @COMPILER@, biên dịch với \texttt{-O3 -march=native -fopenmp}.
\begin{longtable}{|c|c|c|c|c|c|}\hline
\textbf{Số Thread} & \textbf{Lần kiểm tra} & \textbf{Seq} & \textbf{Par1} & \textbf{Par2} & \textbf{Par3}\\ \hline
\endhead
@ROWS@
\end{longtable}
Speedup $= T_{Seq}/T_p$ theo thời gian trung bình, trong ngoặc là hiệu suất (speedup$/p$):
\begin{center}
\begin{tabular}{|c|c|c|c|}\hline
\textbf{Số Thread} & \textbf{Par1} & \textbf{Par2} & \textbf{Par3}\\ \hline
@SPEED@
\end{tabular}
\end{center}
Hệ số ``scale'' $= T_{(@T0@\ thread)}/T_{p}$ của chính từng phiên bản (cho biết khả năng mở rộng theo số thread, tách khỏi phần
tối ưu thuật toán):
\begin{center}
\begin{tabular}{|c|c|c|c|}\hline
\textbf{Số Thread} & \textbf{Par1} & \textbf{Par2} & \textbf{Par3}\\ \hline
@SCALE@
\end{tabular}
\end{center}

\subsection{Đánh giá}
@EVAL@

\section{Link GitHub đến các file liên quan}
@GITHUB@
\end{document}
"""
subs = {
    "LECTURER": esc(args.lecturer), "CLASS": esc(args.klass), "NAME": esc(args.name), "ID": esc(args.id),
    "N": str(n), "ITERS": str(ITERS), "RUNS": str(len(run_ids)), "CORES": str(cores), "T0": str(threads[0]),
    "CPU": esc(info["cpu"]), "COMPILER": esc(info["compiler"]), "SRC": src_desc,
    "CELLS": f"{cells:,}".replace(",", "{,}"), "FLOPS": f"{flops / 1e9:.1f}",
    "TRAFFIC": f"{16 * cells * ITERS / 1e9:.1f}", "TMEM": f"{16 * cells * ITERS / 40e9:.2f}",
    "TH": "16", "TW": "1024",
    "ROWS": result_rows, "SPEED": speed_rows, "SCALE": scale_rows,
    "EVAL": "\n\n".join(ev), "GITHUB": github,
    "CODE_SEQ": code(snippet("// Every neighbour is tested", "// ---------------------------------------------------------------- padded row"),
                     snippet("static double run_seq", "// Par1:")),
    "CODE_P1": code(snippet("static double run_par1", "// Par2:")),
    "CODE_P2": code(snippet("static inline void conv_row", "static void to_padded"),
                    snippet("static double run_par2", "// Par3:")),
    "CODE_P3": code(snippet("static double run_par3", "struct Version")),
}
for k, v in subs.items():
    tex = tex.replace(f"@{k}@", v)
(HERE / "report.tex").write_text(tex)

with tempfile.TemporaryDirectory() as tmp:
    for f in ("report.tex", "logo.png"):
        shutil.copy(HERE / f, tmp)
    for _ in range(3):
        r = subprocess.run(["pdflatex", "-interaction=nonstopmode", "-halt-on-error", "report.tex"],
                           cwd=tmp, capture_output=True, text=True, errors="replace")
        if r.returncode:
            raise SystemExit(r.stdout[-3000:])
    shutil.copy(pathlib.Path(tmp) / "report.pdf", HERE / "report.pdf")
print("Wrote", HERE / "report.pdf")
