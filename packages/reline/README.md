# reline

`require "reline"`: Reline, the line editor of IRB, ruby/reline's own source
at the version CRuby 4.0 ships (CRuby 4.1 ships it too).

- Source: <https://github.com/ruby/reline>, release v0.7.0, commit
  `841ab2f88fc1d190873f19f151e3fb88772d30e7` (2026-08-06). `lib/reline.rb`
  is `reline.rb` here, `lib/reline/**/*.rb` is `reline/**/*.rb`.
- License: Ruby's (`COPYING`) or the 2-clause BSD license (`BSDL`), both
  copied from that commit, with `license_of_rb-readline` for the parts that
  came from rb-readline.

`reline/io/windows.rb` is left out: no target has the Windows console API,
and the `case RbConfig::CONFIG['host_os']` branch that required it is
resolved on every system and pulled in fiddle's importer. The rest is
unchanged except for these hunks, each in its own commit with the reason:

| Where | Upstream | Here | Why |
|---|---|---|---|
| `Reline` module, after the documented API comment | `(Core::ATTR_READER_NAMES).each { \|name\| def_single_delegators :core, :"#{name}", :"#{name}=" }` | the thirteen `def_single_delegators :core, :name, :name=` lines | the delegator form takes a literal symbol list |
| `Reline` module | `def_instance_delegators self, :readline`, and the same for `eof?` and `readmultiline` | `def readline(*args, &block) = Reline.readline(*args, &block)`, and the same for the two | the module itself is no accessor the form takes |
| `Reline::Core`, the readers | `ATTR_READER_NAMES = %i(...).each(&method(:attr_reader))` | the constant, then thirteen `attr_reader` lines | a bound method given as a block is left to run time, where `attr_reader` is not Object's (NoMethodError) |
| `Reline::Config` | `VARIABLE_NAME_SYMBOLS.each { \|v\| attr_accessor v }` | the twelve `attr_accessor` lines, in the table's order | a loop over a table made by `map` and `tr` is left to run time, so the readers did not exist |
| `Reline::Unicode::WIDTH_SCANNER`, `Unicode.calculate_width`, `Unicode.safe_encode` | `\X`, `grapheme_clusters` | `GRAPHEME_LIKE`: a character with the marks, joiner sequences and variation selectors that follow it, or a pair of regional indicators | the regexp engine has no extended grapheme cluster, by design (docs/limitations.md), and the runtime's `grapheme_clusters` answers the characters; the approximation measures and crops what a line editor meets as the gem does (combining marks, emoji sequences, flags), and conjoining Hangul jamo per code point |
| `Reline::IO.decide_io_gate` | the `case RbConfig::CONFIG['host_os']` with the Windows branch | `Reline::ANSI.new` | see above |
| `LineEditor#process_auto_indent` | `new_line = ' ' * n + line.lstrip; @buffer_of_lines[line_index] = new_line` | the String stored first, `new_line` read back from the buffer | a String the method goes on using, stored by a computed index through an Array the analysis cannot bound, is refused where a Struct member could take it (`DialogRenderInfo`'s first); the element and the local are one object either way |

Everything else the gem's documentation shows works as in CRuby:
`Reline.readline` and `readmultiline` on a terminal (raw mode, the cursor
position query, bracketed paste) and on a pipe, the editing keys, the
history, `completion_proc`, `pre_input_hook`, the other documented
accessors, `Reline::Face`, and a module prepended into `LineEditor`.
Cursor motion and deletion step over a combining sequence per code point
where the gem steps per cluster: the editor's other `grapheme_clusters`
calls are the runtime's, which answer the characters (docs/limitations.md).

To update, replace these files with a newer release's `lib/` (without
`reline/io/windows.rb`), carry the hunks above over (the commits that made
them are the list), and update the commit.

The tests in `test/` run in the gate, with `.expected` from CRuby 4.0:
`reline_readline_pipe.rb` reads lines from a pipe, `reline_edit_keys_pipe.rb`
edits a line through the ANSI IO over pipes (backspace, Ctrl-A, Ctrl-K, the
history key), `reline_api_pipe.rb` runs the documented API a shell built on
Reline uses. The terminal path was checked by hand on a pseudo-terminal: the
bytes Reline writes and reads are the same as under CRuby.
