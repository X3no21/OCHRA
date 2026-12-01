import numpy.random as random
import numpy as np
import pandas as pd
import click
import os
import datetime
import math
from tqdm import tqdm
from device_simulation import Prover, Verifier
from system_simulation import Memory, PUF
from programs import Malware
from settings import random_state, random_seed, number_of_provers, num_of_sec_param, sec_param, verbose, mem_exp, bit_size, min_memory_size

number_of_provers = number_of_provers

def print_results(exp_name:str, attestation_results : list[int], expected_value: int) -> None:
    expected_results = all(x == expected_value for x in attestation_results)
    if expected_results:
        print(f'{exp_name} Expected results')

    else:
        num_of_expected = sum([x == expected_value for x in attestation_results])
        perc_failed = 100 - (num_of_expected/len(attestation_results))*100
        print(f'{exp_name} Failed: {perc_failed}% of provers')


def generate_provers(size: int = 4, memory_size:int = 2**mem_exp, bit_size:int = bit_size, random_seed: int = random_seed) -> list[Prover]:
    """Provers with random memory and PUF, seeded for reproducibility."""
    random_state = random.RandomState(random_seed)
    list_of_provers = []
    random_seeds = random_state.randint(2**12, size=size)

    for seed in random_seeds:
        memory = Memory(seed=seed, size=memory_size)
        puf = PUF(seed=seed, bit_size=bit_size)
        list_of_provers.append(Prover(seed=seed, memory=memory, puf=puf))

    return list_of_provers

def save_results(exp_name, attestation_results, expected_value, provers, sec_param, random_seed):
    """Writes one CSV per run under results/."""
    list_of_random_seeds = []
    list_of_memory_sizes = []
    list_of_bit_sizes = []
    list_of_sec_params = []

    for prover in provers:
        list_of_random_seeds.append(prover.seed)
        list_of_memory_sizes.append(prover.memory.size)
        list_of_bit_sizes.append(prover.puf.bit_size)
        list_of_sec_params.append(sec_param)
    seeds_series = pd.Series(list_of_random_seeds)
    results_series = pd.Series(attestation_results)
    expected_value_series = pd.Series(attestation_results)
    memory_sizes_series = pd.Series(list_of_memory_sizes)
    bit_sizes_series = pd.Series(list_of_bit_sizes)
    sec_params_series = pd.Series(list_of_sec_params)
    results_df = pd.concat([seeds_series, results_series, expected_value_series, memory_sizes_series, bit_sizes_series, sec_params_series], axis=1)
    results_df.columns =  ['seed', 'results', 'expected', 'memory size', 'bit size', 'sec param']
    results_df['expected'] = expected_value
    if not os.path.exists(os.path.join(os.getcwd(), 'results')):
        os.mkdir(os.path.join(os.getcwd(), 'results'))
    
    now = datetime.datetime.now()
    m = int(math.log2(prover.memory.size))
    n = len(provers)
    c = prover.puf.bit_size
    s = sec_param
    r = random_seed                                                    
    results_df.to_csv(os.path.join(os.getcwd(), 'results', f'res_{exp_name}-m{m}_n{n}_c{c}_s{s}_r{r}-{now.year}-{now.month}-{now.day}_{now.hour}-{now.minute}.csv'))

def clear_results() -> None:
    results_path = os.path.join(os.getcwd(), 'results')
    if not os.path.exists(results_path):
        return
    
    for f in tqdm(os.listdir(results_path)):
        os.remove(os.path.join(results_path, f))

def new_untampered_provers_test(memory_size: int = 2**mem_exp, bit_size:int = bit_size, number_of_provers:int = number_of_provers,
                                sec_param:int = sec_param, random_seed:int = random_seed, expected_value:int = 0, verbose:bool = verbose):
    """All Provers genuine: every one should pass."""
    exp_name = 'untampered_provers'
    provers = generate_provers(size=number_of_provers, memory_size=memory_size, bit_size=bit_size, random_seed=random_seed)
    verifier = Verifier(provers)
    attestation_results = verifier.run_attestation(sec_param=sec_param, verbose=verbose)
    print_results(exp_name=exp_name, attestation_results=attestation_results, expected_value=expected_value)
    save_results(exp_name=exp_name, attestation_results=attestation_results, expected_value=expected_value, provers=provers, sec_param=sec_param, random_seed=random_seed)
    return attestation_results

def new_tampered_memory_test(memory_size: int = 2**mem_exp, bit_size:int = bit_size, number_of_provers:int = number_of_provers,
                                sec_param:int = sec_param, random_seed:int = random_seed, expected_value:int = 2, verbose:bool = verbose) -> list[int]:
    """Prover i gets (i % 256) + 1 random bits flipped."""
    exp_name = 'tampered_memory'
    provers = generate_provers(size=number_of_provers, memory_size=memory_size, bit_size=bit_size, random_seed=random_seed)
    verifier = Verifier(provers)
    provers = verifier.list_of_provers
    for i in range(len(provers)):
        prover = provers[i]
        indexes = random_state.randint(prover.memory.size, size= (i % 256) + 1 )
        prover.tamper_with_memory(indexes=indexes)

    attestation_results = verifier.run_attestation(sec_param=sec_param, verbose=verbose)
    print_results(exp_name=exp_name, attestation_results=attestation_results, expected_value=expected_value)
    save_results(exp_name=exp_name, attestation_results=attestation_results, expected_value=expected_value, provers=provers, sec_param=sec_param, random_seed=random_seed)
    return attestation_results

def new_malware_test(memory_size: int = 2**mem_exp, bit_size:int = bit_size, number_of_provers:int = number_of_provers,
                                sec_param:int = sec_param, random_seed:int = random_seed, expected_value:int = 2, verbose:bool = verbose) -> list[int]:
    """Roving malware that moves during the attestation."""
    exp_name = 'relocating_malware'
    provers = generate_provers(size=number_of_provers, memory_size=memory_size, bit_size=bit_size, random_seed=random_seed)
    verifier = Verifier(provers)
    m = int(math.log2(memory_size))
    min_mem_exp = int(math.log2(min_memory_size))
    min_malware_size = 8 * (2**(m - min_mem_exp))
    max_malware_size = 64 * (2**(m - min_mem_exp))
    mid_malware_size = int((min_malware_size + max_malware_size) // 2)
    mid_2_malware_size = int((min_malware_size + mid_malware_size) // 2)
    mid_3_malware_size = int((mid_malware_size + max_malware_size) // 2)
    malware_sizes = np.array([min_malware_size, mid_2_malware_size, mid_malware_size, mid_3_malware_size, max_malware_size])
    for i in range(len(provers)):
        size = random_state.choice(malware_sizes, size=1)[0]
        malware = Malware(size=size)  
        provers[i].install_program(malware)

    attestation_results = verifier.run_attestation(sec_param=sec_param, verbose=verbose)  
    print_results(exp_name=exp_name, attestation_results=attestation_results, expected_value=expected_value)
    save_results(exp_name=exp_name, attestation_results=attestation_results, expected_value=expected_value, provers=provers, sec_param=sec_param, random_seed=random_seed)
    return attestation_results

def new_tampered_PUF_test(memory_size: int = 2**mem_exp, bit_size:int = bit_size, number_of_provers:int = number_of_provers,
                                sec_param:int = sec_param, random_seed:int = random_seed, expected_value:int = 1, verbose:bool = verbose) -> list[int]:
    """PUF swapped with a different one."""
    exp_name = 'tampered_PUF'
    provers = generate_provers(size=number_of_provers, memory_size=memory_size, bit_size=bit_size, random_seed=random_seed)
    verifier = Verifier(provers)
    provers = verifier.list_of_provers

    for prover in provers:
        prover.tamper_with_puf()

    attestation_results = verifier.run_attestation(sec_param=sec_param, verbose=verbose)  
    print_results(exp_name=exp_name, attestation_results=attestation_results, expected_value=expected_value)
    save_results(exp_name=exp_name, attestation_results=attestation_results, expected_value=expected_value, provers=provers, sec_param=sec_param, random_seed=random_seed)
    return attestation_results

def new_aged_PUF_test(memory_size: int = 2**mem_exp, bit_size:int = bit_size, number_of_provers:int = number_of_provers,
                                sec_param:int = sec_param, random_seed:int = random_seed, expected_value:int = 4, verbose:bool = verbose) -> list[int]:
    """PUF aged for several cycles: should be flagged as aged, not tampered."""
    exp_name = 'aged_PUF'
    provers = generate_provers(number_of_provers)
    verifier = Verifier(provers)

    for i in range(1,11):
        for prover in provers:
            prover.puf.simulate_ageing()
        attestation_results = verifier.run_attestation(sec_param=sec_param, verbose=verbose)  
        print_results(exp_name=exp_name + f'_it{str(i)}', attestation_results=attestation_results, expected_value=expected_value)
        save_results(exp_name=exp_name + f'_it{str(i)}', attestation_results=attestation_results, expected_value=expected_value, provers=provers, sec_param=sec_param, random_seed=random_seed)

    return attestation_results


@click.command(help="Customize the options for the experiments.")
@click.option("-m", "--memsize", type=click.INT, default=mem_exp, 
              help=f"Sets the exponent for memory size of the simulated devices. The resulting memory will be of size 2^memsize. Default: {mem_exp}")
@click.option("-c", "--crpsize", type=click.INT, default=bit_size, 
              help=f"Sets the exponent for challenge and response size of the PUFs. The resulting CRPs will be of size 2^crpsize. Default: {bit_size}")
@click.option("-n", "--nprovers", type=click.INT, default=number_of_provers, 
              help=f"Sets the numbers of Provers generated. Default: {number_of_provers}")
@click.option("-s", "--secparam", type=click.INT, default=sec_param, 
              help=f"Sets the security parameter (crp_ratio). Should be an integer between 0 and 100. Default: {sec_param}")
@click.option("-p", "--nsecparams", type=click.INT, default=num_of_sec_param, 
              help=f"Sets the numbers of security parameters used. Default: {num_of_sec_param}")
@click.option("-r", "--randseed", type=click.INT, default=random_seed, 
              help=f"Sets the random seed. Default: {random_seed}")
@click.option("-clear", is_flag=True, 
              help=f"removes all the result files")
@click.version_option("0.1.0", prog_name="experiments")
def main(memsize, crpsize, nprovers, secparam, nsecparams, randseed, clear):
    if clear:
        clear_results()
        return
    new_tampered_PUF_test(memory_size=2**memsize, bit_size=crpsize, number_of_provers=nprovers, sec_param=secparam, random_seed=randseed)
    new_aged_PUF_test(memory_size=2**memsize, bit_size=crpsize, number_of_provers=nprovers, sec_param=secparam, random_seed=randseed)
    

if __name__ == '__main__':
    main()