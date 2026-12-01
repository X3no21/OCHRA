# OCHRA: Static Remote Attestation

## Table of Contents

- [Description](#description)
  - [Physical Unclonable Function (PUF)](#physical-unclonable-function-puf)
  - [Strong SRAM PUF and secure channel](#strong-sram-puf-and-secure-channel)
- [Objective](#objective)
- [Repository Structure](#repository-structure)
- [Paper](#paper)
- [License](#license)

## Description

This repository contains OCHRA, a static remote attestation system designed to verify the integrity of a device's memory, using a technology known as strong PUF (Physical Unclonable Function) and the SHA-256 hash algorithm.

### Physical Unclonable Function (PUF)

PUFs are hardware devices that exploit the physical imperfections (introduced during the manufacturing process) of other hardware devices. These imperfections, similar to fingerprints, make it possible to uniquely identify each device.

PUFs operate in a simple way: they take a challenge (usually represented as a bit string) as input and return a response as output. Ideally, for a given challenge, a PUF should always return the same response. However, due to the physical nature of PUFs, small fluctuations can occur that cause variations in the bits of a response. This variability is described by a parameter known as BER (Bit Error Rate), which, with a value between 0 and 1, indicates the percentage of bits that could be flipped in a response.

PUFs are divided into two main categories:

- Weak PUFs are able to handle a limited number of CRPs (Challenge-Response Pairs), i.e. a restricted set of challenges and responses.
- Strong PUFs are able to handle a large number of CRPs, making them suitable for more complex applications.

A fundamental aspect of PUFs is that different devices produce different responses to the same challenge, further increasing their uniqueness.

### Strong SRAM PUF and secure channel

The Prover's PUF is a strong extension of the SRAM PUF of Guajardo et al.: a challenge selects,
through SHA-256, which stable cells of the SRAM start-up pattern make up the response, and the
response is the raw value of those cells. The Verifier needs to reproduce a Prover's responses
without possessing the physical PUF, so at enrollment, in a trusted setting, it receives the
Prover's SRAM image and the mask of its stable cells, and predicts every response from them.

Attestation runs over TLS. The Verifier's certificate is loaded into the Prover's firmware at
provisioning, so TLS authenticates the Verifier and protects the exchange; the Prover holds no
key, and its identity is established by the attestation itself, since only its PUF produces
responses close to the Verifier's model.

See `complete-attestation/tcp/prover/README.md#protocol-overview` for the full sequence as
implemented, and the paper (below) for the underlying design and its formal grounding.

## Objective

The objective of this system is to provide a method to verify that a device is running the correct software and not an altered version. The verification takes place through the request of proofs consisting of a hash of the device's memory state. The process can lead to two outcomes:

- If the software has been altered, the modification must be detected.
- If the software has not been altered, the verification must confirm that everything is in order.

This approach is particularly advantageous for devices with limited resources since it allows monitoring the state of a device without overloading it.

## Repository Structure

This repository is organized into the following directories:

- `complete-attestation/tcp` contains the full system (strong SRAM PUF attestation over TLS) for the memory of a real ESP32, either physical hardware over Wi-Fi or emulated under QEMU. The `verifier` evaluates the memory integrity of other devices, while the `prover` is the device whose memory integrity must be verified. See `complete-attestation/tcp/README.md` for build variants (real hardware/QEMU, memory sizes) and the available tests (end-to-end under QEMU, real-hardware performance sweep).
- `python-simulator` contains the Python simulator used for the security evaluation (1000 simulated Provers per configuration), which models the memory, the PUF behavior (including noise due to BER), roving malware, and PUF aging. See `python-simulator/README.md` for how to run the experiments.
- `test` contains the data collected on the real board (performance measurements and the SRAM characterization), the scripts that collect it, and the scripts that generate the figures from it.
- `tools` contains the helper that writes the figures as pgfplots sources.

## Paper

This repository accompanies the paper describing OCHRA's design and results. Its results section reports the numbers produced by `python-simulator` and by the real-hardware tests under `test/`. The figure scripts write their output to `figures/` at the root of the repository; the figures are pgfplots sources whose styles (`ochraaxis`, `ochrabox`, `ochrabar`) are defined in the paper's preamble.

## License

This project is released under the MIT License, see `LICENSE`.
