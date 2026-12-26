# LAB-HW-15: Verify DMA-BUF Sharing

## Objective

Prove that a DMA-BUF is one memory with several names: write with one device context, read with another one, without a copy.

## Prerequisites

- For `run.gpu.sh`: an Intel or AMD render node.
- For `run.vm.sh`: only the laboratory; the virtual machine has `udmabuf` and a DMA heap.

## Source code

- `examples/hardware-acceleration/zero-copy/va_dmabuf.c`: `vaExportSurfaceHandle`, import with `vaCreateSurfaces`.
- `examples/hardware-acceleration/zero-copy/udmabuf.c`: `UDMABUF_CREATE`, `DMA_HEAP_IOCTL_ALLOC`, `DMA_BUF_IOCTL_SYNC`.

## Procedure

1. Run both parts:

```bash
tests/run.sh labs/LAB-HW-15/run.gpu.sh labs/LAB-HW-15/run.vm.sh
```

2. Read the modifier and the offset of plane 1. Divide the offset by the pitch: how many rows did the driver add?
3. In the program, close the descriptor just after the import. Does the test still pass? Why?
4. In the virtual machine, read `/sys/kernel/debug/dma_buf/bufinfo` during the pause of the program.

## Expected results

```text
exported NV12 1280x720: 1 object(s), 1 layer(s)
  object 0: fd 5, 1433600 bytes, modifier 0x100000000000002
  plane 0: object 0, offset 0, pitch 1280
  plane 1: object 0, offset 942080, pitch 1280
written by B: 77, read by A: 77;  written by A: 200, read by B: 200
mmap of the DMA-BUF: byte 4096 = 200
identity of the buffer: inode 46115
PASS: one memory, two displays
--- virtual machine
udmabuf: 3112960 bytes, written in the memfd, read in the DMA-BUF: 0x5a
dma_heap: 3112960 bytes. bufinfo:
  size     flags    mode     count    exp_name ino      name
  03112960 00000002 00080007 00000002 system 00000002 demo-frame
```

## Validation

Both programs print `PASS`, or show the value that was written through the other name.

## Troubleshooting

| Symptom | Cause | Action |
|---|---|---|
| `vaExportSurfaceHandle: unimplemented` | Old driver | Mesa 18, iHD, or later |
| Import fails with `invalid parameter` | Wrong modifier or number of objects | Copy all the fields of the descriptor |
| `udmabuf: EINVAL` | The memfd is not sealed or not aligned | `F_SEAL_SHRINK`, size multiple of the page |
| `/dev/dma_heap`: permission denied | Root only by default | udev rule |
