# mutex_m

`require "mutex_m"`: `Mutex_m`, which makes an object that includes it act as
a `Thread::Mutex` (`lock`, `unlock`, `try_lock`, `locked?`, `synchronize`,
`sleep`, and the `mu_` names), from ruby/mutex_m, with the changes below.

- Source: the `mutex_m` bundled gem as CRuby 4.0.7 ships it, version 0.3.0
  (<https://github.com/ruby/mutex_m>, `lib/mutex_m.rb`)
- Files: `lib/mutex_m.rb` is `mutex_m.rb` here
- License: Ruby's (`COPYING`) or the 2-clause BSD license (`BSDL`)

Changes from 0.3.0:

- `lock`, `unlock`, `try_lock`, `locked?` and `synchronize` are aliases in the
  module itself. The gem defines them in each includer from an
  `append_features` / `prepend_features` hook (`Mutex_m.define_aliases`).
- The mutex is made on first use. The gem makes it in an `initialize(*args)`
  that runs ahead of the includer's (`mu_initialize`, then `super`), so here
  an includer's own `initialize` needs no `super`.
- `obj.extend(Mutex_m)` gets no `extend_object` hook here, so the gem's
  aliasing into the object's singleton class doesn't happen. Spinel also
  refuses `extend` on a receiver whose creation site it can't see (see
  `docs/limitations.md`, singleton methods). `include` it in the class.
