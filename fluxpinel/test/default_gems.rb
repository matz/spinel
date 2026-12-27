# default_gems.rb -- CRuby with the default gems of its release.
#
# test/run.rb and test/irb.rb run CRuby with `-r` of this file. A machine
# can have a newer version of a default gem (json, stringio, io-wait), and a
# require then takes that version. This file leaves the newer versions out
# of what RubyGems lists, so CRuby runs as on a machine that does not have
# them. Other gems, and a gem activated before this file (the prism of
# test/irb_prism.rb), stay.
#
# CRuby loads error_highlight, did_you_mean and syntax_suggest before a
# `-r`, so the runner turns them off with --disable and this file loads
# them.

module ReleaseDefaultGems
  VERSIONS = Gem::Specification.default_stubs.to_h { |s| [s.name, s.version] }

  def stubs = of_release(super)
  def stubs_for(name) = of_release(super)

  private def of_release(specs)
    specs.reject { |s| (version = VERSIONS[s.name]) && s.version > version }
  end
end
Gem::SpecificationRecord.prepend(ReleaseDefaultGems)

require "error_highlight"
require "did_you_mean"
require "syntax_suggest/core_ext"
