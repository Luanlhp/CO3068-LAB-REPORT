# Lab 4 - Distributed Open MPI (MPI + OpenMP)

Files
- common.h        : kernels, khởi tạo nguồn nổ, hàm convolution dùng chung
- seq.c           : bản tuần tự
- sync_mpi.c      : bản đồng bộ (MPI_Sendrecv rồi mới tính)
- async_mpi.c     : bản bất đồng bộ (MPI_Isend/Irecv, tính vùng trong khi chờ halo)
- build.sh        : biên dịch
- run_benchmark.sh: chạy so sánh, xuất results.csv
- hosts.txt       : hostfile mẫu (sửa IP/slots)

Chạy
    ./build.sh
    ./seq 2048 100
    OMP_NUM_THREADS=4 mpirun -np 3 --hostfile hosts.txt --map-by ppr:1:node --bind-to none -x OMP_NUM_THREADS ./sync_mpi 2048 100
    OMP_NUM_THREADS=4 mpirun -np 3 --hostfile hosts.txt --map-by ppr:1:node --bind-to none -x OMP_NUM_THREADS ./async_mpi 2048 100
    ./run_benchmark.sh 2048 100      # chạy toàn bộ, kết quả trong results.csv

Cần copy cả thư mục (đã build) vào CÙNG đường dẫn trên mọi node.
Tham số: ./prog [N] [iterations]  (mặc định N=2048, 100 bước).
