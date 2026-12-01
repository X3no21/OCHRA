import numpy.random as random

mem_exp = 10
min_memory_size = 2**mem_exp #2**20 if we have 10 provers it takes more than 25 minutes to verify
bit_size = 128 #size of the response in bits: 4 challenge parts x 32 consecutive stable cells each
challenge_size = 2**8 #TODO: make this 2**32 and see where it crashes, then fix that parameter with % 2**32 - 1
min_crps = 2
number_of_provers = 1000
sec_param = 100
verbose = False #verbose = True is a real mess when more than 10 provers are used
num_of_sec_param = 50
random_seed = 42
random_state = random.RandomState(random_seed)