# Triggering a Ruby autoload dispatches through Kernel#require on main,
# so hooks such as Zeitwerk observe autoloaded files and virtual namespaces.
require "tmpdir"

MAIN_OBJ = self
$req_log = []
$fail_once = true

Dir.mktmpdir do |dir|
  real_dir = File.realpath(dir)
  f0 = "#{real_dir}/plain.rb"
  f0s = "#{real_dir}/sent_plain.rb"
  f1 = "#{real_dir}/auto_file.rb"
  f2 = "#{real_dir}/auto_scoped.rb"
  f3 = "#{real_dir}/flaky.rb"
  f4 = "#{real_dir}/sent.rb"
  File.write(f0, "module AutoPlain; V = 10; end\n")
  File.write(f0s, "$sent_plain = 11\n")
  File.write(f1, "module AutoFile; V = 1; end\n")
  File.write(f2, "module Holder; module AutoScoped; V = 2; end; end\n")
  File.write(f3, "module AutoFlaky; V = 3; end\n")
  File.write(f4, "$sent_loaded = 4\n")

  # Unoverridden builtin require via autoload and send(:require)
  Object.autoload(:AutoPlain, f0)
  p [:plain, AutoPlain::V, send(:require, f0s), $sent_plain]

  # Kernel#require alias_method wrapper (Zeitwerk pattern)
  Kernel.module_eval do
    alias_method :autol_orig_require, :require
    def require(path)
      $req_log << [:alias, self.equal?(MAIN_OBJ), File.basename(path)]
      if path.end_with?("/virtual_ns")
        Object.const_set(:AutoVirtual, Module.new { const_set(:X, 99) })
        return true
      end
      if path.end_with?("/flaky.rb") && $fail_once
        $fail_once = false
        raise RuntimeError, "boom"
      end
      autol_orig_require(path)
    end
  end

  Kernel.prepend(Module.new do
    def require(path)
      $req_log << [:prepend, self.equal?(MAIN_OBJ), File.basename(path)]
      super(path)
    end
  end)

  module Holder; end
  Object.autoload(:AutoFile, f1)
  Holder.autoload(:AutoScoped, f2)
  Object.autoload(:AutoVirtual, "#{real_dir}/virtual_ns")
  Object.autoload(:AutoFlaky, f3)

  class Caller
    def go
      [AutoFile::V, Holder::AutoScoped::V, AutoVirtual::X]
    end
  end

  p Caller.new.go

  err = begin
    AutoFlaky::V
  rescue RuntimeError => e
    e.message
  end
  p [:flaky_err, err, Object.autoload?(:AutoFlaky) == f3, AutoFlaky::V]

  p [:send_require, send(:require, f4), $sent_loaded]

  # Core constants preloaded in CRuby do not call Kernel#require
  before = $req_log.length
  _w = Warning
  _os = ObjectSpace
  p [:core_calls, $req_log.length - before]

  p $req_log
end
