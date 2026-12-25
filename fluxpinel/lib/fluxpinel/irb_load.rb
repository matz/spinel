# irb_load.rb -- loads IRB for a session (--irb, --irb-port), or says what
# the build needs.
#
# Fluxpinel runs the irb of the build (IRB_LIBS, tools/gem_dirs.rb), or
# the one that -I or RUBYLIB names. An irb before 1.18 parses with ripper,
# which Fluxpinel has over prism (lib/ripper.rb). irb 1.18 and later parse with prism. When
# the require stops at irb, ripper or prism, the message names the
# libraries and `make libs`, and the process exits with status 1. An other
# LoadError goes on as it is.

begin
  require "irb"
rescue LoadError => e
  raise unless ["irb", "ripper", "prism"].include?(e.path)
  warn "fluxpinel: IRB does not load (#{e.message})."
  warn "IRB on Fluxpinel needs the libraries irb (1.18 or later), reline, prism and rdoc."
  warn "Run `make libs` and then `make` in the directory of Fluxpinel, or name the libraries with -I or RUBYLIB."
  exit 1
end
