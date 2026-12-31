# English

`require "English"`: readable names for the special globals (`$ERROR_INFO`
for `$!`, `$MATCH` for `$&`, `$PID` for `$$`, ...), from ruby/English,
unchanged.

- Source: the `english` default gem as CRuby 4.0.7 ships it, version 0.8.1
  (<https://github.com/ruby/English>, `lib/English.rb`)
- Files: `lib/English.rb` is `English.rb` here
- License: Ruby's (`COPYING`) or the 2-clause BSD license (`BSDL`)

The file is only `alias $NEW $special` lines. The front end resolves an alias
of a special global at parse time (`sp_gvar_alias_collect`,
src/spinel_parse.c): a read of `$NEW` is the node `$special` would have been.

Every name reads its special as CRuby does, `$ERROR_POSITION` (`$@`),
`$NR` / `$INPUT_LINE_NUMBER` (`$.`), `$DEFAULT_OUTPUT` (`$>`, which is
`$stdout`) and `$DEFAULT_INPUT` (`$<`, ARGF) among them.

