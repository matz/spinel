# Guideline: how Fluxpinel finds gems

This document gives the rules for a change of how Fluxpinel finds a gem of
RubyGems. The rules tell what a change must keep. A rule can name a part
that Fluxpinel does not have. The [README](../../README.md) tells which
parts Fluxpinel has, and [design.md](../design.md) tells how they work.

## Terms

- **The interpreter** is the command that reads a Ruby file and runs it
  (`fluxpinel prog.rb`).
- **A binary** is the file that `xpin compile prog.rb` makes. The build
  finds the gems, and the binary has their code.
- **The lock** is the file that Bundler writes: `Gemfile.lock` or
  `gems.locked`. It names one version of each gem.
- **A gemspec** is the Ruby file that describes one gem: its name, its
  version and the gems that it needs.
- **A C extension** is the part of a gem that is written in C. RubyGems
  compiles it at the install, or the gem brings it compiled.
- **A package of spinel** is a library in the directory `packages` of
  spinel, such as `json`.
- **A `path:` gem** is a gem that a Gemfile takes from a directory.
  **A `git:` gem** comes from a Git repository.

## Rules

1. **Fluxpinel does not install a gem.** CRuby installs the gems, and its
   Bundler writes the lock. Fluxpinel only reads the gems that are
   installed.
2. **Fluxpinel does not run Bundler or RubyGems.** Write only the part
   that Fluxpinel needs.
3. **Fluxpinel does not run a Gemfile or a gemspec.** Read the versions
   from the lock. The lock is plain text, not a Ruby program.
4. **Fluxpinel uses the lock only for a program that asks for it.** The
   program asks with `require "bundler/setup"` or with the option
   `-rbundler/setup`. A program that does not ask gets the newest version
   that has the file, also with a lock beside it.
5. **The interpreter and a binary use the same version of each gem for
   the same program.** When the interpreter takes the versions of the
   lock for a program, a binary of that program has them too. When a
   build cannot do that, `xpin compile` prints one line that tells the
   difference. Do not put a different version in the binary without a
   message.
6. **A library that spinel or Fluxpinel has comes before a gem of the
   same name.** Examples are `json`, `date` and `bigdecimal`. A lock does
   not change this. A package of spinel gives one implementation to the
   interpreter and to the compiled code.
7. **Fluxpinel does not load the C extension of a gem.** The require of
   the extension is a LoadError. The Ruby files of the gem load.
8. **The README names each difference from the Bundler of CRuby.** A
   change that adds a difference adds its line to the README.

## Reasons

- An install of a gem uses the network, resolves the dependencies and
  builds C extensions. CRuby does all of this correctly. A second
  implementation in Fluxpinel is a second thing to maintain.
- A Gemfile and a gemspec are Ruby programs. To run them, Fluxpinel needs
  the whole API of Bundler and of RubyGems. To read the lock, it does not.
- The purpose of Fluxpinel is that one program gives the same result in
  the interpreter and in a binary. A version that differs between the two
  with no message breaks that purpose.

## What a change must not do

- Do not copy the source of Bundler or of RubyGems into Fluxpinel.
- Do not evaluate a Gemfile. Do not evaluate a gemspec.
- Do not add a rule for the choice of a gem that only the interpreter
  follows without a message. The same applies to a binary.
- Do not leave a method of Bundler to fail with an unclear error.
  `bundler/setup` can define the module `Bundler`, as CRuby does. A call
  of a method that Fluxpinel does not have raises an error. The error
  names the method and says that Fluxpinel does not have it.

## How much of Bundler to follow

Follow Bundler in the choice of the versions from the lock. The items
below are details of the inside of Bundler. Before a change follows one of
them further, show a real program that needs it.

- The order of the directories on `$LOAD_PATH`.
- The choice between the builds of a gem for different platforms.
- The data of the gemspec of a `path:` gem or a `git:` gem.

An implementation of these items reads the Ruby code of a gemspec with a
regular expression, and such code breaks easily. Each change of Bundler
then needs a change of Fluxpinel.

The line `# stub:` of an installed gemspec is a different case. RubyGems
writes that line in a fixed form, and Fluxpinel can read it.

## Not decided

- Which methods of Bundler Fluxpinel has. The `config/application.rb` of
  a Rails application calls `Bundler.require`.
- Whether Fluxpinel reads `BUNDLE_PATH` and `.bundle/config`.
- How a binary gets the versions of the lock. The first candidate is that
  `xpin compile` reads the lock at build time.

Do not decide one of these items in a pull request. Open an issue and ask.
