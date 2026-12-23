# Defs under run-time conditions, none of which ran, in a class whose superclass
# a required file defines
require_relative "runtime_condition_defs_required_parent_lib/parents"
class ReqC < ReqP
  def m = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def m = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
end
module RM
  class Kid < Deep
    def d = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
    def d = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
  end
end
p ReqC.new.m, RM::Kid.new.d
