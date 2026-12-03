# matrix

`require "matrix"`: `Matrix`, `Vector`, `Matrix::EigenvalueDecomposition`,
`Matrix::LUPDecomposition` and `ExceptionForMatrix`, from ruby/matrix, with
the changes below.

- Source: the `matrix` bundled gem as CRuby 4.0 ships it, version 0.4.3
  (<https://github.com/ruby/matrix>, `lib/matrix.rb` and `lib/matrix/`)
- Files: `lib/matrix.rb` is `matrix.rb` here, `lib/matrix/*.rb` is `matrix/*.rb`
- License: Ruby's (`COPYING`) or the 2-clause BSD license (`BSDL`), both
  copied from the gem

Changes from 0.4.3, each marked `# spinel:` in the source and giving CRuby's
answer. Against ruby/spec `library/matrix`, 336 of its 340 examples pass.

- **`#to_a` copies each row element by element** where 0.4.3 dups it. A row
  holding one kind of element (`Matrix[[1, 2], [3, 4]]`'s Integers) is a
  typed Array here, and so is its dup. `#inverse`, `#rank` and the
  decompositions store Rationals and Floats into the copy, which a typed
  Array refuses. `#inverse` copies its identity matrix's rows this way, and
  `#dup` (`initialize_copy`) does too, so `#collect` / `#map` can store
  `map(&:to_f)`'s Floats.
- `#diagonal?`, `#lower_triangular?` and `#upper_triangular?` pass a block
  `{ |e| e.zero? }` where 0.4.3 passes `&:zero?`, which raised NoMethodError
  (`[]` for Integer) in this file.
- `Matrix::EigenvalueDecomposition`'s working arrays are seeded
  `Array.new(n).fill(0)` where 0.4.3 has `Array.new(n, 0)`. An Integer seed
  makes an Integer-only Array here, and the decomposition stores Floats into
  it; a store of a value whose kind is decided at run time doesn't widen a
  typed Array. `LUPDecomposition#solve` copies its right-hand side element by
  element for the same reason.
- `Matrix#**` with a non-Integer exponent destructures `eigensystem.to_ary`
  where 0.4.3 has `v, d, v_inv = eigensystem`, which left `d` nil in this
  file.
- `Matrix.build`, `Matrix.combine` and `#index` without a block return
  `Enumerator.new { ... }` where 0.4.3 has `to_enum` with arguments, which is
  refused.
- `Matrix.unit` and `Matrix.I` are `def Matrix.unit(n)` / `def Matrix.I(n)`
  calling `identity` where 0.4.3 aliases them in `class << Matrix`. The
  aliases were not found as class methods.
- The deprecation warnings (`#determinant_e`, `#rank_e`, `#elements_to_f` and
  the rest) are `warn` without `uplevel: 1`, so they carry no caller
  location.

Known gaps (the 4 failing ruby/spec examples): `Matrix.new` is private when
called, but `Matrix.private_methods(false)` does not list it;
`Matrix.I` / `Matrix.unit` are not the same Method as `Matrix.identity`
(see the change above); and `Matrix.build(2, 1).each { 1 }` (the blockless
form's Enumerator walked with a block) does not answer the built Matrix yet.

Tests: `test/*.rb`, with snapshots from CRuby 4.0.9 run with
`--enable-frozen-string-literal`.
