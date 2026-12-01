import numpy as np
import numpy.random as random
import array
import pickle
import math
from hashlib import sha256
from system_simulation import PUF, Memory
from programs import Program
from settings import min_crps

class DynamicAttester:
    def __init__(self, puf: PUF):
        self.puf = puf
        self.state = b''

    def log(self, *args):
        """Chains the arguments into the running state hash."""
        hash_function = sha256()
        hashable_args = pickle.dumps(args)
        hash_function.update(self.state)
        hash_function.update(hashable_args)
        self.state = hash_function.digest()

    def get_state(self):
        return self.state

class StaticAttester:
    #the static attester "owns" a dynamic attester that monitors its memory states
    def __init__(self, puf: PUF):
        self.puf = puf
        self.dynamic_attester = DynamicAttester(self.puf)
        self.programs = []

    def print_challenge_response_pair(self, challenge, response):
        self.dynamic_attester.log(challenge, response)
        print(challenge, response)

    def _hash_memory_block(self, mem_block: list[int], response: int, previous_hash: bytes = None) -> bytes:
        """SHA-256 of the block chained with the previous hash."""
        self.dynamic_attester.log(mem_block, response, previous_hash)
        hash_function = sha256()
        shorts_block = array.array('h', mem_block)
        hashable_block = pickle.dumps(shorts_block, -1)
        hash_function.update(hashable_block)
        self.dynamic_attester.log(hash_function.digest())
        if previous_hash:
            hash_function.update(previous_hash)

        self.dynamic_attester.log(hash_function.digest())
        return hash_function.digest()

    def install_program(self, program: Program):
        self.programs.append(program)

    def run_other_programs(self):
        """Lets every installed program (e.g. the malware) take one step."""
        for program in self.programs:
            program.step()

    def run_attestation(self, challenge: int, nonce: int, memory: Memory, sec_param: int = 100, remote_responses_list: list[int] =[], debug: bool = False) -> tuple[bytes, bytes, list[int]]:
        """Random walk over memory driven by PUF responses; returns hash, state and responses."""
        self.dynamic_attester.log(challenge, nonce, debug)
        memory_blocks = memory.get_memory_blocks()
        memory_size = len(memory_blocks)

        number_of_crps = max(min_crps, int(memory_size * sec_param * 0.01))

        response = self.puf.query(challenge + nonce)
        responses_list = [None for x in range(number_of_crps)]
        responses_list[0] = response
        if remote_responses_list != []:
            response = remote_responses_list[0]

        if debug:
            self.print_challenge_response_pair(challenge, response)

        random_seed = (response + nonce) % (2**32 - 1)
        random_state = random.RandomState(random_seed)
        random_walk = random_state.randint(memory_size, size=int(memory_size * math.log2(memory_size)))
        first_block_index = random_walk[0]

        block_hash = self._hash_memory_block(memory_blocks[first_block_index], response)
        self.dynamic_attester.log(random_seed, random_walk, block_hash)

        crp_random_walk = random_state.randint(0, number_of_crps, size=number_of_crps)

        iterations = 0
        for i in random_walk[1:]:
            self.run_other_programs()
            if iterations > number_of_crps:
                crp_random_walk = random_state.randint(0, number_of_crps, size=number_of_crps)

            response_index = crp_random_walk[iterations % number_of_crps]

            if responses_list[response_index] == None:
                response = self.puf.query(response + nonce)
                responses_list[response_index] = response

            else:
                response = responses_list[response_index]

            if remote_responses_list != []:
                response = remote_responses_list[response_index]

            block_hash = self._hash_memory_block(memory_blocks[i], response, block_hash)
            self.dynamic_attester.log(response, block_hash)

            iterations += 1

        dynamic_attestation_result = self.dynamic_attester.get_state()
        return block_hash, dynamic_attestation_result, responses_list

class TamperedStaticAttester(StaticAttester):
    def __init__(self, puf: PUF):
        super().__init__(puf)

    def run_attestation(self, challenge: int, nonce: int, memory: Memory, sec_param: int = 100, remote_responses_list: list[int] =[], debug: bool = True) -> tuple[bytes, bytes, list[int]]:
        self.dynamic_attester.log(challenge, nonce, debug)
        memory_blocks = memory.get_memory_blocks()
        memory_size = len(memory_blocks)

        number_of_crps = max(min_crps, int(memory_size * sec_param * 0.01))

        response = self.puf.query(challenge + nonce)
        responses_list = [None for x in range(number_of_crps)]
        responses_list[0] = response
        if remote_responses_list != []:
            response = remote_responses_list[0]

        if debug:
            self.print_challenge_response_pair(challenge, response)

        random_seed = (response + nonce) % (2**32 - 1)
        random_state = random.RandomState(random_seed)
        random_walk = random_state.randint(memory_size, size=int(memory_size * math.log2(memory_size)))
        first_block_index = random_walk[0]

        block_hash = self._hash_memory_block(memory_blocks[first_block_index], response)
        self.dynamic_attester.log(random_seed, random_walk, block_hash)

        crp_random_walk = random_state.randint(0, number_of_crps, size=number_of_crps)

        iterations = 0
        for i in random_walk[1:]:
            self.run_other_programs()
            if iterations > number_of_crps:
                crp_random_walk = random_state.randint(0, number_of_crps, size=number_of_crps)

            response_index = crp_random_walk[iterations % number_of_crps]

            if responses_list[response_index] == None:
                response = self.puf.query(response + nonce)
                responses_list[response_index] = response

            else:
                response = responses_list[response_index]

            if remote_responses_list != []:
                response = remote_responses_list[response_index]

            block_hash = self._hash_memory_block(memory_blocks[i], response, block_hash)
            self.dynamic_attester.log(response, block_hash)

            iterations += 1

        dynamic_attestation_result = self.dynamic_attester.get_state()
        return block_hash, dynamic_attestation_result, responses_list