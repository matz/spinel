# Kernel#gem knows a gem that is installed in a directory of GEM_PATH, with
# none of its files on $LOAD_PATH yet (the adapters of ActiveRecord call
# `gem "pg"` before `require "pg"`)
require "tmpdir"
require "fileutils"
require "rbconfig"

home = Dir.mktmpdir("fx-gem-home")
FileUtils.mkdir_p(File.join(home, "gems", "fxdemo-1.2.0", "lib"))
FileUtils.mkdir_p(File.join(home, "specifications"))
File.write(File.join(home, "gems", "fxdemo-1.2.0", "lib", "fxdemo.rb"), "module Fxdemo\n  VERSION = \"1.2.0\"\nend\n")
File.write(File.join(home, "specifications", "fxdemo-1.2.0.gemspec"), <<~RUBY)
  # -*- encoding: utf-8 -*-
  # stub: fxdemo 1.2.0 ruby lib

  Gem::Specification.new do |s|
    s.name = "fxdemo"
    s.version = "1.2.0"
    s.summary = "a gem of the test"
    s.authors = ["fluxpinel"]
    s.files = ["lib/fxdemo.rb"]
    s.require_paths = ["lib"]
  end
RUBY
FileUtils.mkdir_p(File.join(home, "gems", "unregistered-1.0"))
program = <<~RUBY
  p gem("fxdemo")
  p gem("fxdemo")
  p require("fxdemo")
  p Fxdemo::VERSION
  %w[fxdemo_that_is_not_there fxd unregistered].each do |name|
    p gem(name)
  rescue LoadError => e
    p e.class
  end
RUBY
system({ "GEM_HOME" => home, "GEM_PATH" => home }, RbConfig.ruby, "-e", program)
FileUtils.rm_rf(home)
