# Integer#pow(e, m) with a modulus that fits 31 bits but whose residues'
# products do not: a 32-bit target multiplied them in 32 bits
p 2.pow(1_000_002, 1_000_003)
p 3.pow(1_000_000_006, 1_000_000_007)
p 12_345.pow(67_890, 2_147_483_647)
p 65_537.pow(65_536, 65_539)
p (-7).pow(3, 1_000_003)
