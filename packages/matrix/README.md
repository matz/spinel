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
answer. Against ruby/spec `library/matrix`, 319 of its 340 examples pass.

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
- `Matrix.build`, `Matrix.combine` and `#index` without a block return
  `Enumerator.new { ... }` where 0.4.3 has `to_enum` with arguments, which is
  refused.
- `Matrix.unit` and `Matrix.I` are `def Matrix.unit(n)` / `def Matrix.I(n)`
  calling `identity` where 0.4.3 aliases them in `class << Matrix`. The
  aliases were not found as class methods.
- The deprecation warnings (`#determinant_e`, `#rank_e`, `#elements_to_f` and
  the rest) are `warn` without `uplevel: 1`, so they carry no caller
  location.

Known gaps (the 21 failing ruby/spec examples):

- `Matrix::EigenvalueDecomposition` on most inputs raises TypeError ("cannot
  store Float into an Array[Integer]"): some of its working arrays start out
  as Integer arrays.
- `#lower_triangular?`, `#upper_triangular?` and `#diagonal?` on some
  matrices, and `Matrix::LUPDecomposition#l` / `#u`, raise NoMethodError
  (`[]` for Integer). `LUPDecomposition#solve` with a Rational result raises
  TypeError.
- `Matrix#**` with a non-integer exponent (computed through the eigenvalue
  decomposition) raises NoMethodError.
- `Matrix.new` is not private, and `Matrix.I` / `Matrix.unit` are not the
  same Method as `Matrix.identity` (see the change above).

Tests: `test/*.rb`, with snapshots from CRuby 4.0.9 run with
`--enable-frozen-string-literal`.
