# Laboratories

The 31 laboratories are directories of the repository. Each one has its source code or uses the programs of `examples/`, a script that runs it, the expected result, and a validation. No laboratory needs a camera or a microphone.

| Script | Command | Environment |
|---|---|---|
| `run.sh` | `tests/run.sh labs/LAB-NAME/run.sh` | Container |
| `run.gpu.sh` | `tests/run.sh labs/LAB-NAME/run.gpu.sh` | Container with the GPUs of the host |
| `run.vm.sh` | `tests/run.sh labs/LAB-NAME/run.vm.sh` | Disposable virtual machine, as root |

| Laboratory | Subject | Environment |
|---|---|---|
| [LAB-HW-01](../../labs/LAB-HW-01/README.md) | Complete PCI and USB hardware inventory | Container |
| [LAB-HW-02](../../labs/LAB-HW-02/README.md) | Enumerate all audio devices using the ALSA C API | Virtual machine |
| [LAB-HW-03](../../labs/LAB-HW-03/README.md) | Enumerate PipeWire nodes and devices | Virtual machine |
| [LAB-HW-04](../../labs/LAB-HW-04/README.md) | Enumerate all V4L2 devices | Virtual machine |
| [LAB-HW-05](../../labs/LAB-HW-05/README.md) | Generate a Media Controller topology graph | Virtual machine |
| [LAB-HW-06](../../labs/LAB-HW-06/README.md) | Enumerate cameras using libcamera | Virtual machine |
| [LAB-HW-07](../../labs/LAB-HW-07/README.md) | Discover GPU Capabilities | GPU |
| [LAB-HW-08](../../labs/LAB-HW-08/README.md) | Enumerate VA-API Profiles and Entry Points | GPU |
| [LAB-HW-09](../../labs/LAB-HW-09/README.md) | Discover NVIDIA NVENC and NVDEC Capabilities | GPU |
| [LAB-HW-10](../../labs/LAB-HW-10/README.md) | Detect Intel Quick Sync Capabilities | GPU |
| [LAB-HW-11](../../labs/LAB-HW-11/README.md) | Hardware-accelerated FFmpeg pipeline | GPU |
| [LAB-HW-12](../../labs/LAB-HW-12/README.md) | A Hardware-Accelerated GStreamer Pipeline | GPU |
| [LAB-HW-13](../../labs/LAB-HW-13/README.md) | Compare hardware and software encoding | GPU |
| [LAB-HW-14](../../labs/LAB-HW-14/README.md) | Measure CPU and GPU Utilization | GPU |
| [LAB-HW-15](../../labs/LAB-HW-15/README.md) | Verify DMA-BUF Sharing | GPU, Virtual machine |
| [LAB-HW-16](../../labs/LAB-HW-16/README.md) | Build a Zero-Copy Camera-to-Encoder Pipeline | Virtual machine |
| [LAB-DBG-01](../../labs/LAB-DBG-01/README.md) | Graphs of a GStreamer Pipeline | Container |
| [LAB-DBG-02](../../labs/LAB-DBG-02/README.md) | Debug the Negotiation of Caps | Container |
| [LAB-DBG-03](../../labs/LAB-DBG-03/README.md) | Generate and analyze FFmpeg filter graphs | Container |
| [LAB-DBG-04](../../labs/LAB-DBG-04/README.md) | Generate PipeWire graph visualizations | Container |
| [LAB-DBG-05](../../labs/LAB-DBG-05/README.md) | Trace V4L2 ioctls with strace | Virtual machine |
| [LAB-DBG-06](../../labs/LAB-DBG-06/README.md) | Trace multimedia system calls | Container |
| [LAB-DBG-07](../../labs/LAB-DBG-07/README.md) | Analyze kernel multimedia events with trace-cmd | Virtual machine |
| [LAB-DBG-08](../../labs/LAB-DBG-08/README.md) | Profile multimedia scheduling latency with perf | Virtual machine |
| [LAB-DBG-09](../../labs/LAB-DBG-09/README.md) | Capture and Filter GStreamer Logs | Container |
| [LAB-DBG-10](../../labs/LAB-DBG-10/README.md) | Custom FFmpeg log callback | Container |
| [LAB-DBG-11](../../labs/LAB-DBG-11/README.md) | Correlate multimedia logs | Virtual machine |
| [LAB-DBG-12](../../labs/LAB-DBG-12/README.md) | Create an automated hardware diagnostic report | GPU |
| [LAB-DBG-13](../../labs/LAB-DBG-13/README.md) | USB microphone hotplug detection | Virtual machine |
| [LAB-DBG-14](../../labs/LAB-DBG-14/README.md) | Camera hotplug recovery | Virtual machine |
| [LAB-DBG-15](../../labs/LAB-DBG-15/README.md) | Generate a complete multimedia system report | GPU |

<!-- include labs/LAB-HW-01/README.md -->

<!-- include labs/LAB-HW-02/README.md -->

<!-- include labs/LAB-HW-03/README.md -->

<!-- include labs/LAB-HW-04/README.md -->

<!-- include labs/LAB-HW-05/README.md -->

<!-- include labs/LAB-HW-06/README.md -->

<!-- include labs/LAB-HW-07/README.md -->

<!-- include labs/LAB-HW-08/README.md -->

<!-- include labs/LAB-HW-09/README.md -->

<!-- include labs/LAB-HW-10/README.md -->

<!-- include labs/LAB-HW-11/README.md -->

<!-- include labs/LAB-HW-12/README.md -->

<!-- include labs/LAB-HW-13/README.md -->

<!-- include labs/LAB-HW-14/README.md -->

<!-- include labs/LAB-HW-15/README.md -->

<!-- include labs/LAB-HW-16/README.md -->

<!-- include labs/LAB-DBG-01/README.md -->

<!-- include labs/LAB-DBG-02/README.md -->

<!-- include labs/LAB-DBG-03/README.md -->

<!-- include labs/LAB-DBG-04/README.md -->

<!-- include labs/LAB-DBG-05/README.md -->

<!-- include labs/LAB-DBG-06/README.md -->

<!-- include labs/LAB-DBG-07/README.md -->

<!-- include labs/LAB-DBG-08/README.md -->

<!-- include labs/LAB-DBG-09/README.md -->

<!-- include labs/LAB-DBG-10/README.md -->

<!-- include labs/LAB-DBG-11/README.md -->

<!-- include labs/LAB-DBG-12/README.md -->

<!-- include labs/LAB-DBG-13/README.md -->

<!-- include labs/LAB-DBG-14/README.md -->

<!-- include labs/LAB-DBG-15/README.md -->
