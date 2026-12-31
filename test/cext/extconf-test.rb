require 'tmpdir'
require 'fileutils'
require_relative '../../tools/cext-extconf'
require_relative '../../tools/cext-record'

Dir.mktmpdir('spinel-extconf-test-') do |dir|
  File.write(File.join(dir, 'sample.c'), 'void Init_sample(void) {}')
  makefile = File.join(dir, 'Makefile')
  File.write(makefile, <<~MAKE)
    TARGET = sample
    target_prefix = /nested
    srcdir = .
    SRCS = sample.c
    rubyhdrdir = /host/ruby/include
    hdrdir = $(rubyhdrdir)
    rubyarchhdrdir = /host/ruby/arch
    arch_hdrdir = $(rubyarchhdrdir)
    INCFLAGS = -I. -I$(hdrdir) -I$(arch_hdrdir)
    CPPFLAGS = -DEXAMPLE=7
    CFLAGS = -arch arm64 -O3 -fno-fast-math -ggdb3 -Wall -fstack-clash-protection -fcf-protection -ffile-prefix-map=/build=/src
    LOCAL_LIBS = vendor/libsample.a
    RUBY_SO_NAME = ruby.4.0
    LIBRUBYARG_SHARED = -l$(RUBY_SO_NAME)
    LIBS = $(LIBRUBYARG_SHARED) -lssl -lcrypto
    DLDFLAGS = -shared -L vendor
  MAKE
  recipe = CextExtconf.recipe(makefile)
  raise 'wrong require feature' unless recipe.fetch('require') == 'nested/sample'
  raise 'wrong source path' unless recipe.fetch('sources') == [File.join(dir, 'sample.c')]
  raise 'host Ruby headers leaked' if recipe.fetch('cflags').any? { |flag| flag.include?('/host/ruby') }
  raise 'extension definition lost' unless recipe.fetch('cflags').include?('-DEXAMPLE=7')
  raise 'native library path lost' unless recipe.fetch('libs').include?(File.join(dir, 'vendor/libsample.a'))
  raise 'library search path lost' unless recipe.fetch('libs').include?('-L' + File.join(dir, 'vendor'))
  raise "host CRuby's library linked" if recipe.fetch('libs').include?('-lruby.4.0')
  raise 'native library lost' unless recipe.fetch('libs').include?('-lssl')
  File.write(makefile, File.read(makefile).sub('-Wall', '-Wall -lm'))
  linked = CextExtconf.recipe(makefile)
  raise 'a CFLAGS library was not linked' unless linked.fetch('libs').include?('-lm') && !linked.fetch('cflags').include?('-lm')
  File.write(makefile, File.read(makefile).sub('-Wall -lm', '-Wall -lruby.4.0').sub('$(LIBRUBYARG_SHARED)', '-l ruby.4.0'))
  separated = CextExtconf.recipe(makefile)
  raise "host CRuby's library linked from CFLAGS or a separated -l" if separated.fetch('libs').include?('-lruby.4.0')
  File.write(makefile, File.read(makefile).sub('-Wall -lruby.4.0', '-Wall').sub('-l ruby.4.0', '$(LIBRUBYARG_SHARED)'))
  plain = File.read(makefile)
  File.write(makefile, plain.sub('LOCAL_LIBS = ', 'LOCAL_LIBS = -lneeded vendor/libfirst.a '))
  words = CextExtconf.recipe(makefile).fetch('libs')
  first = File.join(dir, 'vendor/libfirst.a')
  last = File.join(dir, 'vendor/libsample.a')
  raise 'changed the original archive order' unless words.first(3) == ['-lneeded', first, last]
  raise 'missing dependencies after the last archive' unless words.last(2) == [first, '-lneeded']
  raise 'repeated a trailing library' unless words.count('-lssl') == 1
  File.write(makefile, plain)
  # $objs (bcrypt): make links OBJS, building x86.o from x86.S, while SRCS names x86.c and every .c in the directory.
  File.write(File.join(dir, 'x86.S'), "\t.text\n")
  File.write(File.join(dir, 'unlisted.c'), 'int unlisted(void) { return 0; }')
  File.write(makefile, File.read(makefile).sub('SRCS = sample.c', "SRCS = sample.c unlisted.c sample.c x86.c\nOBJS = sample.o x86.o"))
  assembled = CextExtconf.recipe(makefile)
  raise "OBJS's sources were not taken" unless assembled.fetch('sources') == [File.join(dir, 'sample.c'), File.join(dir, 'x86.S')]
  File.write(makefile, File.read(makefile).sub("SRCS = sample.c unlisted.c sample.c x86.c\nOBJS = sample.o x86.o", 'SRCS = sample.c'))
  plain = File.read(makefile)
  vendor = File.join(dir, 'vendor')
  deep = File.join(vendor, 'deep')
  FileUtils.mkdir_p(deep)
  File.write(File.join(vendor, 'sample.c'), '')
  File.write(File.join(deep, 'packed.c'), '')
  File.write(File.join(vendor, 'bits.S'), '')
  File.write(makefile, plain + <<~MAKE)
    OBJS = sample.o packed.o bits.o
    VPATH = $(srcdir):$(srcdir)/vendor vendor/deep
  MAKE
  sources = [File.join(dir, 'sample.c'), File.join(deep, 'packed.c'), File.join(vendor, 'bits.S')]
  raise 'wrong VPATH sources or order' unless CextExtconf.recipe(makefile).fetch('sources') == sources
  File.write(makefile, plain)
  # A Makefile written on Windows ends its lines in CRLF: a backslash-CRLF
  # continues the line, and a newline after an even run of backslashes ends
  # it (ESCAPED's value is `a\\`), so OBJS stays an assignment of its own.
  plain = File.read(makefile)
  crlf = plain.sub('CPPFLAGS = -DEXAMPLE=7') { "CPPFLAGS = -DEXAMPLE=7 \\\n  -DCONTINUED=1" }
              .sub('SRCS = sample.c') { "SRCS = sample.c unlisted.c\nESCAPED = a\\\\\nOBJS = sample.o" }
  File.binwrite(makefile, crlf.gsub(/\r?\n/, "\r\n"))
  windows = CextExtconf.recipe(makefile)
  raise 'a backslash-CRLF continuation was not joined' unless windows.fetch('cflags').include?('-DCONTINUED=1') && windows.fetch('cflags').include?('-DEXAMPLE=7')
  raise 'a newline after an escaped backslash was joined' unless windows.fetch('sources') == [File.join(dir, 'sample.c')]
  File.write(makefile, plain)
  CextRecord.validate_flags(recipe.fetch('cflags'))
  extra = %w[-O -pedantic -std=gnu2x -funsigned-char -ffunction-sections -fdata-sections]
  File.write(makefile, plain + "CFLAGS += #{extra.join(' ')}\n")
  configured = CextExtconf.recipe(makefile).fetch('cflags')
  raise 'lost extension compiler flags' unless (extra - configured).empty?
  CextRecord.validate_flags(configured)
  %w[-O9 -flto -std=c42 -funknown-sections].each do |flag|
    begin
      CextRecord.validate_flags([flag])
      raise "unsupported flag accepted: #{flag}"
    rescue CextRecord::Refusal
    end
  end
  File.write(makefile, plain)
  File.write(makefile, File.read(makefile).sub('-Wall', '-include custom.h'))
  begin
    CextExtconf.recipe(makefile)
    raise 'unsupported preinclude accepted'
  rescue CextExtconf::Refusal => error
    raise unless error.message.include?('explicit [cext.*]')
  end
end
Dir.mktmpdir('spinel-extconf-configure-') do |dir|
  root = File.join(dir, 'package')
  ext = File.join(root, 'ext/sample')
  FileUtils.mkdir_p(ext)
  File.write(File.join(ext, 'sample.c'), 'void Init_sample(void) {}')
  File.write(File.join(ext, 'extconf.rb'), "require 'mkmf'\n$defs << '-DEXAMPLE=7'\ncreate_makefile('nested/sample')\n")
  cache = File.join(dir, 'cache')
  first = CextExtconf.configure(root, cache: cache, cc: 'cc')
  raise 'configuration did not discover extension' unless first.length == 1
  raise 'configuration wrote into package' if File.exist?(File.join(ext, 'Makefile'))
  makefile = Dir.glob(File.join(cache, 'extconf-*/ext/sample/Makefile')).fetch(0)
  timestamp = File.mtime(makefile)
  second = CextExtconf.configure(root, cache: cache, cc: 'cc')
  raise 'configuration cache missed' unless first == second && File.mtime(makefile) == timestamp
  CextRecord.validate_flags(first.fetch(0).fetch('cflags'))
  File.delete(makefile)
  repaired = CextExtconf.configure(root, cache: cache, cc: 'cc')
  raise 'incomplete configuration cache was reused' unless File.file?(makefile) && repaired == first
  cached_source = first.fetch(0).fetch('sources').fetch(0)
  File.delete(cached_source)
  repaired = CextExtconf.configure(root, cache: cache, cc: 'cc')
  raise 'missing configured source was reused' unless File.file?(cached_source) && repaired == first
  previous = ENV['SPIN_CEXT_RUBY']
  begin
    ENV['SPIN_CEXT_RUBY'] = File.join(dir, 'missing-ruby')
    begin
      CextExtconf.configure(root, cache: cache, cc: 'cc')
      raise 'missing host CRuby accepted'
    rescue CextExtconf::Refusal => error
      raise unless error.message.include?('[cext.*]') && error.message.include?('host CRuby')
    end
  ensure
    previous ? ENV['SPIN_CEXT_RUBY'] = previous : ENV.delete('SPIN_CEXT_RUBY')
  end
end
Dir.mktmpdir('spinel-extconf-place-') do |dir|
  root = File.join(dir, 'gem')
  ext = File.join(root, 'ext/digest/crc')
  lib = File.join(root, 'lib')
  FileUtils.mkdir_p(ext)
  FileUtils.mkdir_p(lib)
  File.write(File.join(ext, 'crc_ext.c'), 'void Init_crc_ext(void) {}')
  File.write(File.join(ext, 'extconf.rb'), "require 'mkmf'\ncreate_makefile('crc_ext')\n")
  feature = -> { CextExtconf.configure(root, cache: File.join(dir, 'cache'), cc: 'cc').first.fetch('require') }
  File.write(File.join(lib, 'crc.rb'), "# require 'digest/crc/crc_ext'\n")
  raise 'comment moved the extension' unless feature.call == 'crc_ext'
  File.write(File.join(lib, 'crc.rb'), "  require('digest/crc/crc_ext')\n")
  raise 'missed the in-place extension' unless feature.call == 'digest/crc/crc_ext'
  File.write(File.join(lib, 'both.rb'), "require \"crc_ext\"\n")
  raise 'lost the installed feature' unless feature.call == 'crc_ext'
end
Dir.mktmpdir('spinel-extconf-generate-') do |dir|
  root = File.join(dir, 'gem')
  ext = File.join(root, 'ext/made')
  FileUtils.mkdir_p(ext)
  File.write(File.join(ext, 'extconf.rb'), "require 'mkmf'\n$objs = %w[made.o part.o]\ncreate_makefile('made')\n")
  File.write(File.join(ext, 'made.c'), 'void Init_made(void) {}')
  File.write(File.join(ext, 'part.rb'), "puts 'int part(void) { return 7; }'\n")
  File.write(File.join(ext, 'depend'), "part.c: part.rb\n\truby $(srcdir)/part.rb > $@\n")
  sources = CextExtconf.configure(root, cache: File.join(dir, 'cache'), cc: 'cc').fetch(0).fetch('sources')
  raise 'a generated source was not made' unless sources.map { |path| File.basename(path) } == %w[made.c part.c] && File.read(sources[1]).include?('return 7')
  raise 'generated into package' if File.exist?(File.join(ext, 'part.c'))
  File.delete(sources[1])
  repaired = CextExtconf.configure(root, cache: File.join(dir, 'cache'), cc: 'cc')
  raise 'lost generated source on cache repair' unless repaired.first.fetch('sources') == sources && File.file?(sources[1])
  File.write(File.join(ext, 'part.rb'), "abort 'no template'\n")
  begin
    CextExtconf.configure(root, cache: File.join(dir, 'cache'), cc: 'cc')
    raise 'a failed rule was accepted'
  rescue CextExtconf::Refusal => error
    raise unless error.message.start_with?('make part.c failed') && error.message.include?('no template')
  end
end
puts 'extconf Makefile flags: OK'
