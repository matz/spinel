# .bundle/spinel.require: what `xpin bundle` writes there, and Bundler.require
# with a file that is missing, older than the Gemfile or of another format.
require "tmpdir"
require "fileutils"
require "rbconfig"

Dir.mktmpdir do |dir|
  dir = File.realpath(dir)
  write = lambda do |path, text|
    FileUtils.mkdir_p(File.dirname("#{dir}/#{path}"))
    File.write("#{dir}/#{path}", text)
  end
  %w[fxa fxb].each do |name|
    write.("gems/#{name}/#{name}.gemspec",
           "Gem::Specification.new { |s| s.name = #{name.dump}; s.version = '1.0'; s.summary = 't'; s.authors = ['t']; s.files = [] }\n")
    write.("gems/#{name}/lib/#{name}.rb", "puts 'load #{name}'\n")
  end
  # gems with no lib/: an executable alone, and other require_paths
  %w[fxexe fxbin fxsrc].each do |name|
    paths = { "fxsrc" => "s.require_paths = ['a/b']; ", "fxbin" => "s.require_paths = ['lib'.freeze]; " }[name]
    write.("gems/#{name}/#{name}.gemspec",
           "Gem::Specification.new { |s| s.name = #{name.dump}; s.version = '1.0'; s.summary = 't'; s.authors = ['t']; #{paths}s.files = [] }\n")
    write.("gems/#{name}/bin/#{name}", "#!/usr/bin/env ruby\n")
  end
  write.("gems/fxsrc/a/b/fxsrc.rb", "puts 'load fxsrc'\n")
  write.("gems/fxbin/test/fxbin.rb", "puts 'load test'\n")
  # an extension alone, and a file in a require path beside lib/
  write.("gems/fx-probe/fx-probe.gemspec",
         "Gem::Specification.new { |s| s.name = 'fx-probe'; s.version = '1.0'; s.summary = 't'; s.authors = ['t']; s.files = [] }\n")
  write.("gems/fx-probe/lib/fx-probe.so", "")
  write.("gems/fxpaths/fxpaths.gemspec",
         "Gem::Specification.new { |s| s.name = 'fxpaths'; s.version = '1.0'; s.summary = 't'; s.authors = ['t']; s.require_paths = ['lib', 'more']; s.files = [] }\n")
  write.("gems/fxpaths/lib/other.rb", "")
  write.("gems/fxpaths/more/fxpaths.rb", "puts 'load fxpaths'\n")
  # an installed gem whose extension is in the extensions folder alone
  write.("home/specifications/fxcext-1.0.gemspec", "# -*- encoding: utf-8 -*-\n# stub: fxcext 1.0 ruby lib\n")
  write.("home/gems/fxcext-1.0/lib/other.rb", "")
  write.("home/extensions/any/1/fxcext-1.0/fxcext.so", "")
  write.("app/Gemfile", <<~RUBY)
    gem "fxa", path: "../gems/fxa"
    group :development, :test do
      gem "fxb", require: ["fxb", true], path: "../gems/fxb"
    end
    gem "fxwin", platforms: :jruby
    install_if -> { false } do
      gem "fxif"
    end
    gem "fxgone", group: :gone
    gem "fxmine", require: false, group: :gone
    gem "fxlazy", require: false, group: :lazy
    gem "fxalt", require: "tmpdir", group: :alt
    gem "fxlate", group: :late
    gem "fxexe", require: false, group: :exe, path: "../gems/fxexe"
    gem "fxbin", group: :exe, path: "../gems/fxbin"
    gem "fxsrc", group: :src, path: "../gems/fxsrc"
    gem "fx-probe", group: :probe, path: "../gems/fx-probe"
    gem "fxpaths", group: :paths, path: "../gems/fxpaths"
    gem "fxcext", group: :cext
  RUBY
  write.("app/Gemfile.lock", <<~LOCK)
    PATH
      remote: ../gems/fxa
      specs:
        fxa (1.0)

    PATH
      remote: ../gems/fxb
      specs:
        fxb (1.0)

    PATH
      remote: ../gems/fxexe
      specs:
        fxexe (1.0)

    PATH
      remote: ../gems/fxbin
      specs:
        fxbin (1.0)

    PATH
      remote: ../gems/fxsrc
      specs:
        fxsrc (1.0)

    PATH
      remote: ../gems/fx-probe
      specs:
        fx-probe (1.0)

    PATH
      remote: ../gems/fxpaths
      specs:
        fxpaths (1.0)

    GEM
      specs:
        fxalt (2.0)
        fxcext (1.0)
        fxgone (2.0)
        fxjava (1.0-java)
        fxlate (2.0)
        fxlazy (2.0)
        fxmine (2.0)

    PLATFORMS
      ruby

    DEPENDENCIES
      fxa!
      fxalt
      fxb!
      fxbin!
      fx-probe!
      fxpaths!
      fxcext
      fxexe!
      fxsrc!
      fxgone
      fxlate
      fxlazy
      fxmine
  LOCK
  file = "#{dir}/app/.bundle/spinel.require"

  env = { "RUBYOPT" => nil, "RUBYLIB" => nil, "GEM_HOME" => "#{dir}/home", "GEM_PATH" => "#{dir}/home" }
  ENV.each_key { |k| env[k] = nil if k.start_with?("BUNDLE") }
  # (the Gemfiles below read these)
  %w[CI DB FX FXA G GEM L P V].each { |k| env[k] = nil }
  bundle = lambda do |title, more = {}, *args|
    puts "== #{title}"
    # (the ruby that xpin bundle starts has its own gem directories)
    clean = env.merge("GEM_HOME" => nil, "GEM_PATH" => nil).merge(more)
    out = IO.popen([clean, RbConfig.ruby, "bundle", *args, chdir: "#{dir}/app", err: [:child, :out]], &:read)
    puts out.gsub(dir, "DIR")
    puts "exit #{$?.exitstatus}"
  end
  run = lambda do |title, script = "require 'bundler/setup'; Bundler.require", more = {}|
    puts "== #{title}"
    out = IO.popen([env.merge(more), RbConfig.ruby, "-e", <<~RUBY, chdir: "#{dir}/app"], &:read)
      begin
        #{script}
      rescue Bundler::BundlerError => e
        puts "\#{e.class}: \#{e.message}"
      end
    RUBY
    puts out.gsub(dir, "DIR")
    puts "exit #{$?.exitstatus}"
  end

  puts "== without bundler/setup"
  puts IO.popen([env, RbConfig.ruby, "-e", <<~RUBY, chdir: "#{dir}/app"], &:read)
    p defined?(Bundler)
    begin
      require "bundler"
    rescue LoadError => e
      puts e.message
    end
    p defined?(Bundler)
  RUBY

  run.("no file")
  bundle.("an argument", {}, "--all")
  bundle.("xpin bundle", "BUNDLE_APP_CONFIG" => "#{dir}/elsewhere")
  puts File.read(file)
  run.("the file", "require 'bundler/setup'; p Bundler.require(:default, :test)")
  run.("respond_to?", "require 'bundler/setup'; p Bundler.respond_to?(:require), Bundler.respond_to?(:setup)")
  run.("a method that is not here", "require 'bundler/setup'; begin; Bundler.setup; rescue NoMethodError => e; puts e.message; end")
  run.("a gem of the lock that is not installed", "require 'bundler/setup'; Bundler.require(:gone)")
  run.("one that is not installed, with require: false", "require 'bundler/setup'; Bundler.require(:lazy)")
  run.("gems with an executable and no lib/", "require 'bundler/setup'; p Bundler.require(:exe)")
  run.("a gem whose file is outside lib/", "require 'bundler/setup'; Bundler.require(:src)")
  write.("gems/fxsrc/fxsrc.gemspec",
         "Gem::Specification.new { |s| s.name = 'fxsrc'; s.version = '1.0'; s.summary = 't'; s.authors = ['t']; s.require_paths += ['a/b']; s.files = [] }\n")
  run.("a gem that adds a require path", "require 'bundler/setup'; Bundler.require(:src)")
  ["s.require_paths = %w<lib>", "s.require_paths = %W|lib|.freeze", "# s.require_paths = ['src']\n  s.require_paths = %w! lib !"].each do |paths|
    write.("gems/fxsrc/fxsrc.gemspec",
           "Gem::Specification.new do |s|\n  s.name = 'fxsrc'; s.version = '1.0'; s.summary = 't'; s.authors = ['t']; s.files = []\n  #{paths}\nend\n")
    run.("a gem with #{paths.inspect}", "require 'bundler/setup'; p Bundler.require(:src)")
  end
  write.("n\nl/Gemfile", "gem 'fxn', path: 'fxn'\n")
  write.("n\nl/Gemfile.lock", "PATH\n  remote: fxn\n  specs:\n    fxn (1.0)\n\nPLATFORMS\n  ruby\n\nDEPENDENCIES\n  fxn!\n")
  write.("n\nl/fxn/fxn.gemspec", "Gem::Specification.new { |s| s.name = 'fxn'; s.version = '1.0'; s.summary = 't'; s.authors = ['t']; s.files = [] }\n")
  write.("n\nl/fxn/lib/fxn.rb", "puts 'load fxn'\n")
  write.("n\nl/.bundle/spinel.require", "# spinel.require 1 Gemfile\nfxn\tdefault\ttrue\n")
  other = { "BUNDLE_GEMFILE" => "#{dir}/n\nl/Gemfile" }
  run.("bundler/setup alone, a folder with a line break", "require 'bundler/setup'; puts 'ok'", other)
  run.("a folder with a line break", "require 'bundler/setup'; Bundler.require", other)
  # CRuby loads a compiled extension by the name of its gem
  write.("gems/fxsrc/lib/fxsrc.so", "")
  run.("a gem with an extension and no .rb of its name", "require 'bundler/setup'; p Bundler.require(:src)")
  FileUtils.rm_r("#{dir}/gems/fxsrc/lib")
  run.("a gem with a hyphen and an extension alone", "require 'bundler/setup'; p Bundler.require(:probe)")
  run.("a gem with a file in a require path beside lib/", "require 'bundler/setup'; p Bundler.require(:paths)")
  run.("a gem with an extension in the extensions folder", "require 'bundler/setup'; p Bundler.require(:cext)")
  # (--disable=gems leaves the lock unread: the file of the gem is not passed over)
  puts "== a path gem with --disable=gems"
  out = IO.popen([env, RbConfig.ruby, "--disable=gems", "-rbundler/setup", "-e", "Bundler.require", chdir: "#{dir}/app", err: [:child, :out]], &:read)
  puts out.lines.grep(/GemRequireError|Gem Load Error/).map { |line| line[/(There was|Gem Load).*/] }
  puts "exit #{$?.exitstatus}"
  FileUtils.mv("#{dir}/gems/fxexe", "#{dir}/gems/away")
  run.("an executable gem that was removed", "require 'bundler/setup'; Bundler.require(:exe)")
  Dir.mkdir("#{dir}/gems/fxexe")
  run.("an executable gem whose folder is empty", "require 'bundler/setup'; Bundler.require(:exe)")
  Dir.rmdir("#{dir}/gems/fxexe")
  FileUtils.mv("#{dir}/gems/away", "#{dir}/gems/fxexe")
  run.("one that is not installed, with a library as require:", "require 'bundler/setup'; Bundler.require(:alt)")
  run.("one that is not installed, after one that is", "require 'bundler/setup'; Bundler.require(:default, :late)")

  old = Time.now - 60
  File.utime(old, old, file)
  run.("a Gemfile newer than the file")
  File.utime(old, old, "#{dir}/app/Gemfile")
  run.("a Gemfile as old as the file")
  File.write(file, "# spinel.require 2 Gemfile\nfxa\tdefault\ttrue\n")
  run.("another format version")
  File.write(file, "")
  run.("an empty file")
  File.write(file, "# spinel.require 1\nfxa\tdefault\ttrue\n")
  run.("no Gemfile in the first line")
  File.write(file, "# spinel.require 1 Gemfile\nfxa default true\n")
  run.("a line of another format")
  ["\tdefault\ttrue", "fxa\t\ttrue", "fxa\tdefault\t", "fxa\tdefault,\ttrue", "fxa\tdefault\ta,", "fxa\tdefault\ta,,b", "fxa\tdefault\ttrue\tx"].each do |line|
    File.write(file, "# spinel.require 1 Gemfile\n#{line}\n")
    run.("the line #{line.inspect}")
  end
  # a second Gemfile of the folder: the file of the other one is refused
  write.("app/Gemfile.other", %(gem "fxb", path: "../gems/fxb"\n))
  FileUtils.cp("#{dir}/app/Gemfile.lock", "#{dir}/app/Gemfile.other.lock")
  File.utime(old, old, "#{dir}/app/Gemfile.other")
  other = { "BUNDLE_GEMFILE" => "#{dir}/app/Gemfile.other" }
  File.write(file, "# spinel.require 1 Gemfile\nfxa\tdefault\ttrue\n")
  run.("the file of another Gemfile", "require 'bundler/setup'; Bundler.require", other)
  bundle.("xpin bundle for the second Gemfile", other)
  puts File.read(file)
  run.("the second Gemfile", "require 'bundler/setup'; Bundler.require", other)
  run.("the first Gemfile again")
  File.write(file, "# spinel.require 1 Gemfile\nfxa\tdefault\ttrue\nfxnone\tdefault\ttrue\n")
  run.("a gem that the lock does not have")
  File.write(file, "# spinel.require 1 Gemfile\nfxa\tdefault\ttrue\nfxjava\tdefault\ttrue\n")
  run.("a gem that the lock has for another platform alone")
  File.write(file, "# spinel.require 1 Gemfile\nbundler\tdefault\ttrue\njson\tdefault\ttrue\nfxa\tdefault\ttrue\n")
  run.("bundler and a library, which the lock does not list")
  File.rename("#{dir}/app/Gemfile.lock", "#{dir}/app/lock.away")
  run.("no lockfile")
  File.rename("#{dir}/app/lock.away", "#{dir}/app/Gemfile.lock")
  File.write(file, "# spinel.require 1 Gemfile\n")
  run.("a file with no gem", "require 'bundler/setup'; p Bundler.require")
  run.("BUNDLE_GEMFILE that is not there", "require 'bundler/setup'", { "BUNDLE_GEMFILE" => "#{dir}/nope" })

  write.("app/Gemfile", "gem 'fxa', require: 'a,b'\n")
  bundle.("a require: with a comma")
  write.("app/Gemfile", 'gem "fxa", require: "a\tb"')
  bundle.("a require: with a tab")
  write.("app/Gemfile", 'gem "fxa", require: ["a\nb"]')
  bundle.("a require: with a newline")
  ['""', '"x,y"', '"x\ty"', '"x\ny"'].each do |group|
    write.("app/Gemfile", "gem 'fxa', group: :#{group}\n")
    bundle.("the group :#{group}")
  end
  bundle.("BUNDLE_GEMFILE that is not there, for xpin bundle", { "BUNDLE_GEMFILE" => "#{dir}/nope" })
  write.("app/Gemfile", "gem 'fxa', require: []\ngem 'fxb', require: nil\n")
  bundle.("require: with nothing")
  puts File.read(file)
  # the forms that stop the command, which takes the old file away
  File.write(file, "old\n")
  { "env" => "env 'FXA' do\n  gem 'fxa'\nend\n", "a return" => "return unless ENV['FXA']\ngem 'fxa'\n",
    "a list that grows" => "list = []\nlist << 'fxa' if ENV['FXA']\nlist.each { |name| gem name }\n",
    "gemspec" => "gemspec\n", "eval_gemfile" => "eval_gemfile 'Gemfile.other'\n",
    "gemspec in a branch" => "gemspec if ENV['FXA']\n", "eval_gemfile in a branch" => "eval_gemfile 'x' if File.exist?('x')\n",
    "or return" => "ENV['FXA'] or return\ngem 'fxa'\n", "&& return" => "ENV['FXA'] && return\ngem 'fxa'\n",
    "a case arm that returns" => "case ENV['FXA']\nwhen nil then return\nend\ngem 'fxa'\n",
    "options in braces" => "gem 'fxa', { require: ENV['FXA'] }\n", "a multiple assignment" => "a, b = ENV['FXA'], 1\ngem 'fxa' if a\n",
    "an unset name" => "gem ENV['GEM']\n",
    "a return in a value" => "x = (ENV['FXA'] || return)\ngem 'fxa'\n", "a return in parentheses" => "(return if ENV['FXA'])\ngem 'fxa'\n",
    "a return in begin" => "begin; return if ENV['FXA']; end\ngem 'fxa'\n", "a return under if true" => "if true; return if ENV['FXA']; end\ngem 'fxa'\n",
    "a return in a block" => "[1].each { return if ENV['FXA'] }\ngem 'fxa'\n",
    "a return in a path block" => "path '../gems' do; return if ENV['FXA']; end\ngem 'fxa'\n",
    "an instance variable" => "@x ||= ENV['FXA']\ngem 'fxa' if @x\n",
    "an operator write" => "@x = 0\n@x += ENV.fetch('FXA', '0').to_i\ngem 'fxa' if @x > 0\n",
    "a global &&=" => "$x = true\n$x &&= ENV['FXA']\ngem 'fxa' if $x\n",
    "a constant path" => "X = Module.new\nX::Y ||= ENV['FXA']\ngem 'fxa' if X::Y\n",
    "if" => "if ENV['FXA']\n  gem 'fxa'\nend\n", "a modifier" => "gem 'fxa' unless ENV['FXA']\n",
    "a variable" => "db = ENV.fetch('DB', 'a')\ncase db\nwhen 'a' then gem 'fxa'\nend\n",
    "a name" => "gem ENV['GEM'] || 'fxa'\n", "a group" => "gem 'fxa', group: ENV['G']&.to_sym\n",
    "a list" => "ENV['L'].to_s.split.each { |name| gem name }\n" }.each do |title, text|
    write.("app/Gemfile", text)
    File.write(file, "old\n")
    bundle.("stops at #{title}")
    p File.exist?(file)
  end
  write.("app/Gemfile", "module Other; ENV = {}; end\nENV['FX'] ||= '1'\nputs 'ci' if ENV['CI']\nputs 'other' if Other::ENV['x']\nENV['FX'] or puts('unset')\n[1].each { next if ENV['CI'] }\nwhile ENV['NONE']; break; end\n[1].each { |n| break if ENV['CI'] }\ndef skip = (return if ENV['CI'])\ngem 'fxa', ENV['V'], path: ENV['P'] || '../gems/fxa'\n")
  bundle.("an ENV read with no bearing on the list")
  puts File.read(file)
  write.("app/Gemfile", "# encoding: iso-8859-1\ngem 'fxa', require: \"caf\xe9\"\n".b)
  bundle.("a require: of an ISO-8859-1 Gemfile")
  puts File.read(file, encoding: "UTF-8")
  write.("app/Gemfile", "gem 'fxa', require: \"caf\\xff\"\n")
  bundle.("a require: that is not UTF-8")
  p File.exist?(file)
  write.("app/Gem\nfile", "gem 'fxa'\n")
  bundle.("a Gemfile name with a line break", { "BUNDLE_GEMFILE" => "#{dir}/app/Gem\nfile" })
  p File.exist?(file)
  write.("app/Gemfile", "exit\n")
  bundle.("a Gemfile that exits")
  write.("app/Gemfile", "gem 'fxa', path: '../gems/fxa'\nFile.write(__FILE__, \"gem 'fxb'\\n\", mode: 'a')\n")
  bundle.("a Gemfile that changes while it is read")
  p File.exist?(file)
  write.("app/Gemfile", "gem\n")
  puts "== a Gemfile that raises"
  p system(env.merge("GEM_HOME" => nil, "GEM_PATH" => nil), RbConfig.ruby, "bundle", chdir: "#{dir}/app", err: File::NULL)
end
