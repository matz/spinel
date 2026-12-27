# The answer of Hash#compare_by_identity is the hash itself, in the
# identity mode, and a call chained onto it reads that hash. The variants
# (compare_by_identity_chained_*) are one shape each.
h = { a: 1 }
p h.compare_by_identity.size
p h.compare_by_identity?
