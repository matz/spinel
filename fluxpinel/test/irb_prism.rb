# irb_prism.rb -- the prism of one version for the IRB of CRuby.
#
# test/irb.rb runs CRuby with `-r` of this file before irb. FX_PRISM_VERSION
# is the version of the prism that Fluxpinel runs. With no such line, the
# require of prism in irb takes the newest prism of the machine, which can
# be another version on each machine.

gem "prism", ENV.fetch("FX_PRISM_VERSION")
