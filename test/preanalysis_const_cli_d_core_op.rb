# spinel: not-cruby -- exercises Spinel CLI -D pruning beside a reopened core operator
# A reopened core operator leaves `NAME = v unless defined?(NAME)` alone:
# defined? dispatches nothing, so the -D value still prunes `require ... if
# NAME`. A guard that calls (Object.const_defined?) is not trusted once
# Module#const_defined? is reopened, and its require is kept.
require "tmpdir"

dir = File.join(Dir.tmpdir, "spinel_pre_const_core_op_#{Process.pid}")
Dir.mkdir(dir)
begin
  [["class String; def >=(o) = true; end", "defined?(FLAG)"],
   ["class Integer; def ==(o) = true; end", "defined?(FLAG)"],
   ["class FalseClass; def ! = true; end", "defined?(FLAG)"],
   ["module Comparable; def >=(o) = true; end", "(defined?(FLAG))"],
   ["class Module; def const_defined?(*) = false; end", "Object.const_defined?(:FLAG)"]].each_with_index do |(reopen, guard), i|
    rb = File.join(dir, "m#{i}.rb")
    File.write(rb, <<~RUBY)
      #{reopen}
      FLAG = true unless #{guard}
      require "spinel_nonexistent_flagged_gem" if FLAG
      puts "pruned"
    RUBY
    lg = IO.popen(["bin/spinel", "--strict-require", "-D", "FLAG=false", "--dump-load-graph", rb],
                  err: File::NULL, &:read)
    puts "#{reopen.split(";").first} / #{guard}: #{lg.lines.first.to_s.strip}"
  end
ensure
  Dir.children(dir).each { |f| File.delete(File.join(dir, f)) }
  Dir.rmdir(dir)
end
