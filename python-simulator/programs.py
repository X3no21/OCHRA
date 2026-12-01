import numpy as np
import numpy.random as random
from system_simulation import Memory
from custom_functions import needs_memory
from settings import random_state

class Program:
    def __init__(self):
        pass

    def install(self):
        pass

    def step(self):
        pass

class Malware(Program):
    #TODO: a program could not get the memory in the initializer, but get it assigned to it later
    #this would simplify the implementation of a generic "install_program" in the prover
    def __init__(self, size: int = 1, memory: Memory = None, location: int = -1):
        self.size = size
        self.memory = memory
        self.location = location
        self.payload = list(random_state.randint(2, size=self.size))

    @needs_memory
    def backup_existing_memory(self):
        self.memory_backup = list(self.memory.get_memory_chunk(location=self.location, size=self.size))

    def install(self, memory: Memory = None):
        """Writes the payload at location, backing up what was there."""
        if not self.memory and not memory:
            raise Exception('a Malware object needs to be associated to a memory')

        elif not self.memory:
            self.memory = memory

        if self.location == -1:
            self.location = self.gen_new_location()

        self.backup_existing_memory()

        indexes = []
        for i in range(self.size):
            indexes.append(self.location + i)

        self.memory.modify_memory(indexes, self.payload)

    def get_current_indexes(self):
        return [x for x in range(self.location, self.location + self.size)]

    @needs_memory
    def step(self):
        """Restores the old spot and moves the payload somewhere else."""
        relocate = 0
        if relocate == 1:
            return

        new_location = self.gen_new_location()
        old_indexes = self.get_current_indexes()
        self.memory.modify_memory(old_indexes, self.memory_backup)

        self.location = new_location
        self.backup_existing_memory()
        self.install()
    
    @needs_memory
    def gen_new_location(self):
        return random_state.randint(self.memory.size - self.size - 1)