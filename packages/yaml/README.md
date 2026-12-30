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
