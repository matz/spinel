# yaml

`require "yaml"`: Psych under the name CRuby's `lib/yaml.rb` gives it.
`yaml.rb` is Spinel's own.

`require "yaml/store"`: YAML::Store, the PStore that keeps its table as
YAML, from CRuby 4.0.9's `lib/yaml/store.rb`; it is `yaml/store.rb` here.
It needs the pstore package. License: Ruby's (`COPYING`) or the 2-clause
BSD license (`BSDL`).

`yaml/store.rb` is unchanged except for its first line, the comment
`# frozen_string_literal: false`, which is removed: Spinel's String
literals are always frozen, and it warns of the comment in every program
that requires the file. The file changes no literal.

A YAML::Store keeps what this psych dumps and loads: Strings, numbers,
Symbols, true, false, nil, and Arrays and Hashes of them. An object of a
program's own class, a Struct among them, raises NotImplementedError from
the dump, where CRuby writes a `!ruby/struct:` or `!ruby/object:` tag (and
then refuses to load it: YAML::Store permits Symbol alone). So the
`Person` example in store.rb's comment, kept as CRuby has it, does not run
here; the same store with Hashes does.
