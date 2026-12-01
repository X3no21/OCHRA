import time
import numpy.random as random
from tqdm import tqdm
from system_simulation import PUF, Memory
from attesters import StaticAttester, TamperedStaticAttester
from programs import Program
from custom_functions import int_to_bits
from settings import min_memory_size, challenge_size

class Prover:
    def __init__(self, seed: int = 42, memory: Memory = None, puf: PUF = None):
        self.seed = seed
        if not memory:
            self.memory = Memory(self.seed)
        else:
            self.memory = memory

        if not puf:
            self.puf = PUF(self.seed)
        else:
            self.puf = puf

        self.static_attester = StaticAttester(self.puf)

    def install_program(self, program: Program):
        program.install(self.memory)
        self.program = program
        self.static_attester.install_program(self.program)

    def run_enrollment(self) -> int:
        return self.puf.seed

    def gen_copy(self) -> "Prover":
        """The Verifier's copy: same memory, noise-free PUF model."""
        memory_copy = self.memory.gen_copy()
        learned_seed = self.run_enrollment()
        puf_model = PUF(seed=learned_seed, bit_size=self.puf.bit_size, bit_error_rate=self.puf.bit_error_rate, ageing_factor=self.puf.ageing_factor, noiseless=True)
        return Prover(seed=self.seed, memory=memory_copy, puf=puf_model)

    def run_attestation(self, challenge: int, nonce: int, sec_param: int = 100, remote_responses_list: list[int] =[]) -> tuple[bytes, bytes, list[int]]:
        static_attestation_result = self.static_attester.run_attestation(challenge=challenge, nonce=nonce, memory=self.memory, sec_param=sec_param, remote_responses_list=remote_responses_list)
        return static_attestation_result

    def tamper_with_memory(self, indexes: list[int] = None, size: int = 4) -> None:
        """Flips the bits at indexes (random ones if None)."""
        if indexes is None:
            indexes = random.RandomState(self.seed).randint(min_memory_size, size=size)

        self.memory.modify_memory(indexes)

    def tamper_with_puf(self) -> None:
        self.puf.tamper_with()

    def tamper_with_static_attestation(self):
        self.static_attester = TamperedStaticAttester(self.puf)

    def simulate_ageing(self, ageing_factor: float = 0.01):
        self.puf.simulate_ageing(ageing_factor=ageing_factor)

    def __repr__(self):
        return 'Prover ' + str(self.seed)

class Verifier:
    def __init__(self, list_of_provers: list[Prover] = []):
        self.list_of_provers = list_of_provers
        self.list_of_prover_copies = []
        if list_of_provers:
            for prover in list_of_provers:
                self.list_of_prover_copies.append(prover.gen_copy())

    def assign_prover(self, prover: Prover) -> None:
        self.list_of_provers.append(prover)
        self.list_of_prover_copies(prover.gen_copy())

    def check_remote_responses(self, remote_responses_list: list[int] = [], local_responses_list: list[int] = [], local_puf: PUF = None, verbose: bool = False):
        """0 = within MAX_ERRORS, 1 = aged, 2 = past AGING_MAX_ERRORS (tampered PUF)."""
        if verbose:
            print(f'remote responses = \t{remote_responses_list}\nlocal responses = \t{local_responses_list} ')
        
        perc_of_flipped_bits = self._check_remote_responses(remote_responses_list=remote_responses_list, local_responses_list=local_responses_list, local_puf=local_puf)
        
        if not perc_of_flipped_bits:
            return 0

        if perc_of_flipped_bits * local_puf.bit_size > local_puf.AGING_MAX_ERRORS:
            return 2

        else:
            return 1

    def _check_remote_responses(self, remote_responses_list: list[int] = [], local_responses_list: list[int] = [], local_puf: PUF = None, verbose: bool = False):
        """Fraction of flipped bits of the first response past MAX_ERRORS, or False if none is."""
        if verbose:
            print(f'remote responses = \t{remote_responses_list}\nlocal responses = \t{local_responses_list} ')

        remote_response = remote_responses_list[0]
        local_response = local_responses_list[0]

        for i in range(len(remote_responses_list) - 1):
            remote_response = remote_responses_list[i + 1]
            local_response = local_responses_list[i + 1]
            if (remote_response != None and local_response != None):
                remote_bits = int_to_bits(remote_response, local_puf.bit_size)
                local_bits = int_to_bits(local_response, local_puf.bit_size)

                number_of_flipped_bits = 0
                for i in range(local_puf.bit_size):
                    number_of_flipped_bits += abs(remote_bits[i] - local_bits[i])

                perc_of_flipped_bits = number_of_flipped_bits / local_puf.bit_size
                if number_of_flipped_bits > local_puf.MAX_ERRORS:
                    if verbose:
                        print(f'Remote PUF has exceeded its error threshold.')
                        print(f'remote response = \t{remote_response} \t{remote_bits}\nlocal response = \t{local_response} \t{local_bits}')
                        print(f'Tolerated {local_puf.MAX_ERRORS} of {local_puf.bit_size} bits, saw {number_of_flipped_bits}')
                    return perc_of_flipped_bits
        return False

    def run_attestation(self, sec_param:int = 100, random_seed: int = 42, verbose: bool = False) -> list[int]:
        """One verdict per Prover: 0 ok, 1 PUF tampered, 2 static fail, 3 dynamic fail, 4 PUF aged."""
        random_state = random.RandomState(random_seed)
        challenge = random_state.randint(challenge_size)
        nonce = int(time.time())
        results = []
        for i in tqdm(range(len(self.list_of_provers))):
            remote_prover = self.list_of_provers[i]
            local_prover = self.list_of_prover_copies[i]
            remote_attestation_result = remote_prover.run_attestation(challenge=challenge, nonce=nonce, sec_param=sec_param)
            remote_static_attestation_result, remote_dynamic_attestation_result, remote_responses_list = remote_attestation_result
            local_attestation_result = local_prover.run_attestation(challenge=challenge, nonce=nonce, sec_param=sec_param, remote_responses_list=remote_responses_list)
            local_static_attestation_result, local_dynamic_attestation_result, local_responses_list = local_attestation_result

            result = 0
            messages = [f'Remote attestation succeded for {remote_prover}\nremote hash: \t{remote_attestation_result}\nlocal hash: \t{local_attestation_result}\n',
                        f'remote PUF compromised.\nremote responses = {remote_responses_list}\nlocal responses = {local_responses_list}\nnumber of responses = {len(remote_responses_list)}\n',
                        f'STATIC attestation failed for {remote_prover}\nremote hash: \t{remote_static_attestation_result}\nlocal hash: \t{local_static_attestation_result}\n',
                        f'DYNAMIC attestation failed for {remote_prover}\nremote hash: \t{remote_dynamic_attestation_result}\nlocal hash: \t{local_dynamic_attestation_result}\n',
                        f'remote PUF aged. RETRY?\nremote responses = {remote_responses_list}\nlocal responses = {local_responses_list}\nnumber of responses = {len(remote_responses_list)}\n'
                        ]
            remote_responses_integrity_result = self.check_remote_responses(remote_responses_list, local_responses_list, local_prover.puf)
            if  remote_responses_integrity_result == 2:
                result = 1
            
            elif remote_responses_integrity_result == 1:
                result = 4

            elif remote_static_attestation_result != local_static_attestation_result:
                result = 2

            elif remote_dynamic_attestation_result != local_dynamic_attestation_result:
                result = 3

            else:
                result = 0

            results.append(result)

            if verbose:
                print(messages[result])

        return results