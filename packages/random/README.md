# random

`require "random/formatter"`: `Random::Formatter`, CRuby's
`lib/random/formatter.rb` (`random_bytes`, `hex`, `base64`,
`urlsafe_base64`, `uuid`, `uuid_v7`, `alphanumeric`), on a Random, on the
Random class, and in a class of the program's own that includes it and
defines `bytes` (and `random_number`, for `alphanumeric`).

- Source: CRuby 4.0.9 (revision `3e93b23afcec3433f6aecc34b5d832799d754238`),
  `lib/random/formatter.rb`; it is `random/formatter.rb` here
- License: Ruby's (`COPYING`) or the 2-clause BSD license (`BSDL`)

`random/formatter.rb` is unchanged except for these hunks:

| Where | Upstream | Here | Why |
|---|---|---|---|
| line 1 | `# -*- coding: us-ascii -*-` | removed | Spinel's Strings are UTF-8, and it warns of the comment in every program that requires the file. The file is ASCII. |
| end of the file | nothing: random.c includes the module in Random and extends the Random class with it | `class Random; include Random::Formatter; end`, and a forwarder on the class for each of the module's methods | a module cannot extend a builtin class in a compiled program. Each forwarder draws from a Random that the default generator seeds, so `Random.srand` makes the class's answers repeat, as in CRuby |

A Random's draws are PCG's, not CRuby's Mersenne Twister, so a seeded
Random gives other strings than CRuby's. Their shapes are the same.

`Object#extend(Random::Formatter)`, which ruby/spec's
`library/random/formatter` uses, is refused: an object cannot take a module
at run time. Include the module in a class instead.

To update, replace `random/formatter.rb` with a newer CRuby's, drop its
first line again, and keep the block at its end.
