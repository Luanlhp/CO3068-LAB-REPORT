#!/usr/bin/env python3
"""Build report.pdf (and report.tex) from results.csv and machine.txt written by bench.sh.
Needs pdflatex with the Vietnamese packages.
Usage: python3 report/make_report.py [--results results.csv] [--machine machine.txt] [--github URL]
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
ap.add_argument("--results", default=str(ROOT / "results.csv"))
ap.add_argument("--machine", default=str(ROOT / "machine.txt"))
args = ap.parse_args()

def esc(s):
    for a, b in (("\\", r"\textbackslash{}"), ("&", r"\&"), ("%", r"\%"), ("#", r"\#"), ("_", r"\_"), ("$", r"\$")):
        s = s.replace(a, b)
    return s

def num(x, d=3):
    return f"{x:.{d}f}"

info = dict(l.strip().split("=", 1) for l in open(args.machine) if "=" in l)
n, S, cores = int(info["n"]), int(info["steps"]), int(info["cores"])
data = collections.defaultdict(dict)          # (version, p) -> {run: (total, compute)}
identical = True
for r in csv.DictReader(open(args.results)):
    data[(r["version"], int(r["procs"]))][int(r["run"])] = (float(r["total_s"]), float(r["compute_s"]))
    identical &= r["identical"] == "yes"
seq = data[("sequential", 1)]
run_ids = sorted(seq)
mean = {k: statistics.mean(t for t, _ in v.values()) for k, v in data.items()}
T1 = mean[("sequential", 1)]
tc = statistics.mean(c for _, c in seq.values()) / (n * n * S)
VERS = ["blocking", "nonblocking", "2d"]
PAR = dict(zip(VERS, ["Par1", "Par2", "Par3"]))
procs = sorted({p for v, p in data if v != "sequential"})

def snippet(fname, start, stop):
    text = (ROOT / "src" / fname).read_text()
    a = text.index(start)
    a = text.rfind("\n", 0, a) + 1
    b = text.index(stop, a)
    b = text.rfind("\n", 0, b) + 1
    return textwrap.dedent(text[a:b]).rstrip()

def code(*parts):
    return "\\begin{codebox}\n" + "\n\n".join(parts) + "\n\\end{codebox}\n"

# ---- result table (same layout as the reference report) ----
rows = []
for p in procs:
    block = []
    for i, run in enumerate(run_ids):
        label = str(p) if i == len(run_ids) // 2 else ""
        vals = [seq[run][0]] + [data[(v, p)][run][0] for v in VERS]
        block.append(f"{label} & {run} & " + " & ".join(num(x, 4) for x in vals) + r" \\* \cline{2-6}")
    means = [T1] + [mean[(v, p)] for v in VERS]
    block.append(" & Trung Bình & " + " & ".join(num(x, 4) for x in means) + r" \\ \hline")
    rows.append("\n".join(block))
result_rows = "\n".join(rows)

speed_rows = "\n".join(
    f"{p} & " + " & ".join(f"{T1 / mean[(v, p)]:.2f} ({100 * T1 / mean[(v, p)] / p:.0f}\\%)" for v in VERS) + r" \\ \hline"
    for p in procs)

# ---- evaluation text, derived from the data ----
(bv, bp) = min((k for k in mean if k[0] != "sequential"), key=mean.get)
best = mean[(bv, bp)]
evals = []
evals.append(f"So với chương trình tuần tự (trung bình {num(T1, 2)} s), cấu hình song song nhanh nhất là {PAR[bv]} với "
             f"{bp} process: {num(best, 2)} s, tức speedup khoảng {T1 / best:.2f}.")
if len(procs) > 1:
    by_p = ", ".join(f"{p} process: {num(statistics.mean(mean[(v, p)] for v in VERS), 2)} s" for p in procs)
    evals.append(f"Thời gian trung bình của ba bản song song theo số process là {by_p}.")
over = [p for p in procs if p > cores]
if over:
    evals.append(f"Máy đo chỉ có {cores} nhân, nên với {', '.join(map(str, over))} process thì các process phải chia sẻ "
                 "CPU (oversubscribe). Vì vậy không thể kỳ vọng thời gian giảm thêm khi số process vượt quá số nhân.")
diffs = []
for p in procs:
    lo = min(VERS, key=lambda v: mean[(v, p)])
    hi = max(VERS, key=lambda v: mean[(v, p)])
    overlap = min(t for t, _ in data[(hi, p)].values()) <= max(t for t, _ in data[(lo, p)].values())
    diffs.append((p, lo, hi, mean[(hi, p)] - mean[(lo, p)], overlap))
txt = "; ".join(f"với {p} process là {num(d * 1000, 0)} ms" for p, _, _, d, _ in diffs)
if all(o for *_, o in diffs):
    evals.append(f"Chênh lệch giữa bản nhanh nhất và chậm nhất trong ba bản song song: {txt}. Khoảng thời gian các lần "
                 "đo của chúng chồng lên nhau, nên chưa thể kết luận bản nào tốt hơn. Trên một máy, trao đổi biên chỉ là "
                 "sao chép bộ nhớ vài chục kB mỗi bước, rất nhỏ so với việc cập nhật hàng triệu ô.")
else:
    clear = ", ".join(f"{PAR[lo]} nhanh hơn {PAR[hi]} ở {p} process" for p, lo, hi, _, o in diffs if not o)
    evals.append(f"Chênh lệch giữa bản nhanh nhất và chậm nhất trong ba bản song song: {txt}. Trong đó {clear} một cách "
                 "rõ ràng (các khoảng đo không chồng nhau); các trường hợp còn lại nằm trong sai số đo.")
if any(T1 / mean[(v, p)] > p for v in VERS for p in procs):
    evals.append("Một vài giá trị speedup lớn hơn số process một chút là do thời gian tuần tự dao động giữa các lần đo, "
                 "không nên hiểu là speedup siêu tuyến tính.")
evals.append("Tất cả ma trận kết quả của các bản song song đều \\textbf{trùng từng byte} với bản tuần tự (so bằng lệnh "
             "\\texttt{cmp}), tức là không mất độ chính xác." if identical else
             "\\textbf{Cảnh báo: có ít nhất một kết quả song song khác với bản tuần tự.}")

def model(p, ts, tw):
    t = n * n * S * tc / p + S * 2 * (ts + 8 * n * tw) + 16 * n * n * tw * (p - 1) / p
    return n * n * S * tc / t
model_rows = "\n".join(
    label + " & " + " & ".join(f"{model(p, ts, tw):.2f}" for p in (2, 4, 8, 16, 32)) + r" \\ \hline"
    for label, ts, tw in (("Ethernet 1 Gb", 50e-6, 8e-9), ("InfiniBand", 2e-6, 1e-10)))

src_desc = ("ma trận tự sinh để kiểm thử (nền sạch, có vài vùng nhiễm xạ hình tròn)"
            if info["input"] == "synthetic" else r"ma trận trong file \texttt{" + esc(info["input"]) + "}")
github = r"\url{" + args.github + "}" if args.github else r"\textcolor{red}{[Điền link GitHub của bạn vào đây]}"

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
{\LARGE\bfseries Báo cáo lab 2}\\[7mm]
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
Bài toán mô phỏng sự lan truyền chất phóng xạ theo phương trình đối lưu -- khuếch tán -- phân rã
\[ \frac{\partial C}{\partial t} + u\nabla C = D\nabla^2 C - (\lambda + k)C \]
trên ma trận $@N@ \times @N@$, với $D = 1000$, $k = 10^{-4}$, $\lambda = 3\cdot10^{-5}$, $u = (3.3;\,1.4)$ trong
100 giây đầu. Đạo hàm đối lưu dùng sơ đồ upwind, Laplacian dùng sai phân 5 điểm, tích phân thời gian bằng Euler tường minh.
Những điểm đề bài không nêu rõ được chọn như sau:
\begin{itemize}
\item Mỗi ô có diện tích 10 km$^2$ nên $dx = dy = \sqrt{10^7} \approx 3162.28$ m (coi $D$, $u$ theo đơn vị SI).
\item $dt = 1$ s, tức 100 vòng lặp. Giới hạn ổn định của sơ đồ tường minh khoảng 496 s.
\item Chỉ số cột tăng về phía Đông, chỉ số hàng tăng về phía Nam.
\item Ngoài biên ma trận luôn bằng 0 (zero padding). Ô ``sạch'' là ô có giá trị đúng bằng 0.
\end{itemize}

\subsection{Sequential simulation}
Chương trình dùng hai ma trận $(n+2)\times(n+2)$ cho bước hiện tại và bước kế tiếp. Viền ngoài luôn bằng 0 nên vòng
lặp trong không cần kiểm tra biên. Mỗi bước, hàm \texttt{update\_row()} tính từng hàng, đếm số ô sạch rồi hoán đổi
hai ma trận. Khối lượng tính toán là $\Theta(n^2 S)$ với $S$ là số bước.
@CODE_SEQ@

\subsection{Parallel simulation}
Có ba phiên bản song song dùng MPI two-sided, ký hiệu Par1, Par2 và Par3. Cả ba đều phân phối ma trận bằng
\texttt{MPI\_Scatterv}, thu kết quả bằng \texttt{MPI\_Gatherv} (bản ``v'' để xử lý được trường hợp $n$ không chia hết
cho số process $p$) và đếm số ô sạch bằng \texttt{MPI\_Reduce}.

\textbf{Par1 (\texttt{mpi\_blocking}): chia theo hàng, giao tiếp blocking.} Mỗi bước, mỗi process trao đổi một hàng biên
với hai process lân cận bằng \texttt{MPI\_Send}/\texttt{MPI\_Recv}, tính khối của mình, gọi \texttt{MPI\_Barrier} và
\texttt{MPI\_Reduce}; rank 0 phát tín hiệu dừng bằng \texttt{MPI\_Bcast}. Để tránh deadlock, rank chẵn gửi trước rồi
nhận, rank lẻ nhận trước rồi gửi.
@CODE_V1@

\textbf{Par2 (\texttt{mpi\_nonblocking}): chia theo hàng, giao tiếp non-blocking.} Process gọi
\texttt{MPI\_Irecv}/\texttt{MPI\_Isend}, tính các hàng bên trong (không cần dữ liệu biên) trong lúc dữ liệu đang truyền,
sau đó \texttt{MPI\_Waitall} rồi tính hàng đầu và hàng cuối. Bỏ \texttt{MPI\_Barrier} vì phụ thuộc dữ liệu đã đồng bộ
các process lân cận; số ô sạch của mọi bước được reduce một lần dưới dạng mảng.
@CODE_V2@

\textbf{Par3 (\texttt{mpi\_2d}): chia khối 2 chiều.} Các process được xếp thành lưới bằng \texttt{MPI\_Cart\_create}.
Mỗi khối trao đổi 2 hàng và 2 cột với 4 láng giềng; cột được mô tả bằng \texttt{MPI\_Type\_vector}. Stencil 5 điểm
không cần trao đổi góc.
@CODE_V3@

\textbf{Về độ chính xác.} Giá trị mới chỉ phụ thuộc vào giá trị của bước trước. Cả bốn chương trình dùng chung một hàm
tính, cùng thứ tự phép toán kiểu \texttt{double}, biên dịch với \texttt{-ffp-contract=off} và không dùng
\texttt{-ffast-math}, nên kết quả trùng nhau từng bit.

\subsection{Phân tích lý thuyết}
Gọi $t_c$ là thời gian tính một ô, $t_s$ là độ trễ khởi tạo thông điệp, $t_w$ là thời gian truyền một byte. Khi đó
$T_1 = n^2 S t_c$ và $T_p = T_1/p + S\,T_{step} + T_{dist}$.
\begin{center}
\begin{tabular}{|c|c|c|}\hline
\textbf{Phiên bản} & \textbf{Chi phí trao đổi biên mỗi bước} & \textbf{Collective mỗi bước}\\ \hline
Par1 & $\approx 4(t_s + 8n t_w)$ & Barrier, Reduce, Bcast\\ \hline
Par2 & $\approx 2(t_s + 8n t_w)$, che một phần bởi tính toán & không\\ \hline
Par3 & $\approx 4(t_s + 8n t_w/\sqrt{p})$, che một phần & không\\ \hline
\end{tabular}
\end{center}
\begin{itemize}
\item Par3 rẻ hơn Par2 khi $2t_s + 32 n t_w/\sqrt{p} < 16 n t_w$, chỉ có thể xảy ra khi $p > 4$. Với $p = 2$, lưới
$2 \times 1$ chính là cách chia theo hàng.
\item Để giữ hiệu suất của vòng lặp thời gian, chia 1 chiều cần khối lượng công việc tăng theo $p^2$, chia 2 chiều chỉ
cần tăng theo $p$ (chưa kể độ trễ).
\item Phân phối và thu ma trận qua rank 0 tốn $T_{dist} \approx 16 n^2 t_w$. Tỉ số $p\,T_{dist}/T_1 = 16 p t_w/(S t_c)$
không phụ thuộc $n$, nên với chỉ 100 bước, đây là giới hạn chính của speedup trên mạng chậm.
\end{itemize}
Speedup dự đoán của Par2 với $t_c = @TC@$ ns lấy từ thời gian tính tuần tự đo được. Thông số mạng là giá trị điển hình
được giả định (Ethernet: 50 $\mu$s, 8 ns/byte; InfiniBand: 2 $\mu$s, 0.1 ns/byte), \textbf{không phải số đo}.
\begin{center}
\begin{tabular}{|l|c|c|c|c|c|}\hline
\textbf{Số process} & 2 & 4 & 8 & 16 & 32\\ \hline
@MODEL@
\end{tabular}
\end{center}

\section{Kết quả mô phỏng và đánh giá}
\subsection{Kết quả}
Seq là thời gian chạy tuần tự; Par1, Par2, Par3 là thời gian của ba phiên bản song song (đơn vị: giây, gồm phân phối,
vòng lặp và thu kết quả, không gồm đọc/ghi file). Cột Seq dùng chung @RUNS@ lần đo tuần tự cho mọi số process.
Môi trường đo: @CPU@, @CORES@ nhân, một node; @MPI@. Dữ liệu: @SRC@, kích thước $@N@ \times @N@$, @S@ bước.
\begin{longtable}{|c|c|c|c|c|c|}\hline
\textbf{Số Process} & \textbf{Lần kiểm tra} & \textbf{Seq} & \textbf{Par1} & \textbf{Par2} & \textbf{Par3}\\ \hline
\endhead
@ROWS@
\end{longtable}
Speedup $= T_{Seq}/T_p$ tính theo thời gian trung bình, trong ngoặc là hiệu suất (speedup$/p$):
\begin{center}
\begin{tabular}{|c|c|c|c|}\hline
\textbf{Số Process} & \textbf{Par1} & \textbf{Par2} & \textbf{Par3}\\ \hline
@SPEED@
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
    "N": str(n), "S": str(S), "TC": f"{tc * 1e9:.2f}", "RUNS": str(len(run_ids)), "CORES": str(cores),
    "CPU": esc(info["cpu"]), "MPI": esc(info["mpi"].replace("mpirun (Open MPI)", "Open MPI")), "SRC": src_desc,
    "ROWS": result_rows, "SPEED": speed_rows, "MODEL": model_rows,
    "EVAL": "\n\n".join(evals), "GITHUB": github,
    "CODE_SEQ": code(snippet("common.hpp", "// Update `len` cells", "// Number of cells"),
                     snippet("sequential.cpp", "double compute = 0;", "for (int i = 0; i < n; ++i) std::memcpy(&map")),
    "CODE_V1": code(snippet("mpi_blocking.cpp", "// Even ranks send first", "int main"),
                    snippet("mpi_blocking.cpp", "int step = 0, stop", "rows.gather")),
    "CODE_V2": code(snippet("mpi_nonblocking.cpp", "for (int step = 1; step <= p.steps", "MPI_Reduce(local.data()")),
    "CODE_V3": code(snippet("mpi_2d.cpp", "MPI_Datatype column;", "MPI_Reduce(local.data()")),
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
