import array
import pickle
from hashlib import sha256

def needs_memory(f):
    """Decorator: fails if the program has no memory assigned."""
    def wrapper(*args):
        if not args[0].memory:
            raise Exception('Cannot use without a Memory')
        else:
            return f(*args)

    return wrapper

def is_power_of_2(i: int) -> bool:
    return (i & (i - 1) == 0) and i !=0

def hash_memory_block(mem_block: list[int], previous_hash: bytes = None) -> bytes:
    hash_function = sha256()
    shorts_block = array.array('h', mem_block)
    hashable_block = pickle.dumps(shorts_block, -1)
    hash_function.update(hashable_block)

    if previous_hash:
        hash_function.update(previous_hash)

    return hash_function.digest()

def int_to_bits(number: int, bit_size: int) -> list[int]:
    """MSB first, padded to bit_size."""
    list_of_bits = []
    while number > 0:
        list_of_bits = [number % 2] + list_of_bits
        number = number // 2

    while(len(list_of_bits) < bit_size):
        list_of_bits = [0] + list_of_bits

    return list_of_bits

def bits_to_int(list_of_bits: list[int]) -> int:
    number = 0
    size = len(list_of_bits)
    for i in range(size):
        b = list_of_bits[i]
        number += (2**(size - i - 1)) * b
    return number