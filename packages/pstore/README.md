# pstore

`require "pstore"`: PStore, ruby/pstore's transactional store of a Hash
in a file, written with Marshal (a bundled gem since Ruby 3.4).

- Source: <https://github.com/ruby/pstore>, release v0.2.1, the version
  CRuby 4.0 bundles; `lib/pstore.rb` is `pstore.rb` here
- License: Ruby's (`COPYING`) or the 2-clause BSD license (`BSDL`), both
  copied from that release

`pstore.rb` is unchanged except for these hunks:

| Where | Upstream | Here | Why |
|---|---|---|---|
| `open_and_lock_file`, `save_data_with_atomic_file_rename_strategy` | `File.new(filename, **RD_ACCESS)`, and so for `RDWR_ACCESS` and `WR_ACCESS` | the keywords of each Hash written at the call: `File.new(filename, mode: IO::RDONLY \| IO::BINARY, encoding: Encoding::ASCII_8BIT)` | `File.new` here takes the keywords written at the call, and a `**h` gave it none: the file opened read-only and was not made. The constants stay, unused |
| `save_data_with_atomic_file_rename_strategy` | `File.unlink(temp_file) rescue nil` | `File.unlink(temp_filename) rescue nil` | `File.unlink` takes a path String here, not a File it would convert with `to_path`. It is the same file: the temp file's own name |

A store file is Marshal's format, so a file CRuby wrote reads here and one
written here reads in CRuby, objects of the program's own classes
included. A subclass with its own `dump` and `load` keeps the table in
another format; `yaml/store` (the yaml package) is one.

To update, replace `pstore.rb` with a newer release's `lib/pstore.rb` and
apply the hunks above again.
