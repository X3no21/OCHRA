"""Runs the five security experiments with the paper's parameters; CSVs go to results/."""
from experiments import (
    new_untampered_provers_test,
    new_tampered_memory_test,
    new_malware_test,
    new_tampered_PUF_test,
    new_aged_PUF_test,
)

new_untampered_provers_test()
new_tampered_memory_test()
new_malware_test()
new_tampered_PUF_test()
new_aged_PUF_test()

print("ALL MAIN EXPERIMENTS DONE")
