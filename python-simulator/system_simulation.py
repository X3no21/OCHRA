import hashlib
import hmac
import numpy.random as random
import numpy as np
from custom_functions import int_to_bits, bits_to_int, is_power_of_2
from settings import min_memory_size

class PUF:
    """SRAM PUF read through an indexed challenge-response interface, calibrated on the ESP32 measurements."""

    REGION_BITS = 32768         # 4 KB of RTC slow memory reserved for responses
    STABLE_FRACTION = 0.8171    # measured share of stable cells
    CHALLENGE_PARTS = 4         # one area per part
    ERROR_THRESHOLD = 24 / 128  # above this the round is rejected
    AGING_ERROR_THRESHOLD = 32 / 128  # between the two thresholds the PUF is aged, above it tampered

    def __init__(self, seed: int = 42, bit_size: int = 128, bit_error_rate: float = 0.00369,
                 ageing_factor: float = 0.02, noiseless: bool = False):
        self.seed = seed
        self.bit_size = bit_size
        self.bit_error_rate = bit_error_rate
        self.ageing_factor = ageing_factor
        self.noiseless = noiseless
        self._build_region()

    def _build_region(self):
        """Lays out the stable cells and takes the first power-up reading."""
        total_stable = int(self.REGION_BITS * self.STABLE_FRACTION)
        self.area_size = total_stable // self.CHALLENGE_PARTS
        base, spare = divmod(self.bit_size, self.CHALLENGE_PARTS)
        self.bits_per_area = [base + (1 if i < spare else 0) for i in range(self.CHALLENGE_PARTS)]
        self.cells = random.RandomState(self.seed).randint(0, 2, size=self.CHALLENGE_PARTS * self.area_size).astype(np.uint8)
        self.power_on()

    def power_on(self):
        """New power-up: each cell differs from its reference with probability BER."""
        if self.noiseless:
            self.cells_now = self.cells
            return

        flips = random.RandomState(self._derive_seed(0, f'power-on:{self.bit_error_rate}')).random_sample(len(self.cells)) < self.bit_error_rate
        self.cells_now = self.cells ^ flips.astype(np.uint8)

    def _derive_seed(self, challenge: int, salt: str) -> int:
        key = str(self.seed).encode()
        msg = f'{challenge}:{salt}'.encode()
        digest = hmac.new(key, msg, hashlib.sha256).digest()
        return int.from_bytes(digest[:4], 'big')

    def _offsets(self, challenge: int) -> list[int]:
        """Hashes each challenge part with its area index into a start offset inside that area."""
        offsets = []
        for area in range(self.CHALLENGE_PARTS):
            if challenge < 2 ** 32:
                part = (challenge + 0x9E3779B9 * (area + 1)) & 0xFFFFFFFF
            else:
                part = (challenge >> (32 * area)) & 0xFFFFFFFF
            digest = hashlib.sha256(part.to_bytes(4, 'big') + bytes([area])).digest()
            offsets.append(int.from_bytes(digest[:4], 'big') % self.area_size)
        return offsets

    def _read(self, challenge: int, cells) -> int:
        list_of_bits = []
        for area, offset in enumerate(self._offsets(challenge)):
            base = area * self.area_size
            for i in range(self.bits_per_area[area]):
                list_of_bits.append(int(cells[base + (offset + i) % self.area_size]))
        return bits_to_int(list_of_bits)

    def query(self, challenge: int) -> int:
        """Reads this boot's cells (what the Prover sends)."""
        return self._read(challenge, self.cells_now)

    def query_clean(self, challenge: int) -> int:
        """Reads the reference cells (what the Verifier expects)."""
        return self._read(challenge, self.cells)

    def tamper_with(self):
        """Replaces the cells with unrelated ones."""
        self.seed = int(random.RandomState(self.seed).randint(self.seed + 10))
        self._build_region()

    def simulate_ageing(self):
        self.bit_error_rate += self.ageing_factor
        self.power_on()

    @property
    def MAX_ERRORS(self) -> int:
        return round(self.ERROR_THRESHOLD * self.bit_size)

    @property
    def AGING_MAX_ERRORS(self) -> int:
        return round(self.AGING_ERROR_THRESHOLD * self.bit_size)

    def __repr__(self):
        return 'PUF n.' + str(self.seed) + ', BER = ' + str(self.bit_error_rate)

class Memory:
    def __init__(self, seed: int = 42, size: int = min_memory_size, mem: list[int] = []):
        if len(mem) != 0:
            self._mem = mem
            self.size = len(self._mem)
        else:
            if not (is_power_of_2(size) and size >= min_memory_size):
                raise Exception('invalid memory size')

            self.size = size

            self._mem = random.RandomState(seed).randint(2, size=self.size)

    def get_memory_chunk(self, location: int, size: int):
        return self._mem[location:location+size]

    def get_memory_blocks(self, block_size: int = 32) -> list[list[int]]:
        """Splits the memory into blocks of block_size bits."""
        if not (is_power_of_2(block_size) and block_size < self.size):
            raise Exception('invalid block size')

        memory_blocks = []
        for i in range(int((self.size / block_size))):
            memory_blocks.append(self._mem[i*block_size : (i + 1)*block_size])

        return memory_blocks

    def __repr__(self):
        ret = ''
        memory_blocks = self.get_memory_blocks()
        for mb in memory_blocks:
            ret += ''.join([str(i) for i in mb]) + '\n'

        return ret

    def __eq__(self, other) -> bool:
        return all(self._mem == other._mem)

    def print_mem(self):
        pass

    def gen_copy(self):
        return Memory(mem=np.copy(self._mem))

    def modify_memory(self, indexes: list[int], values: list[int] = []) -> None:
        """Flips the bits at indexes, or sets them to values if given."""
        counter = 0
        for i in indexes:
            if i >= 0 and i <= len(self._mem):
                self._mem[i] = (self._mem[i] + 1) % 2
                if values != []:
                    self._mem[i] = values[counter]
                    counter += 1

