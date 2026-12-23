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

# a nearer class of the name main defines itself, and a class with a builtin's
# name that the required file opens too
module Own
  class Near
    def n = :inner
  end
  class NearKid < Near
    def n = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
    def n = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
  end
  class Array
    def a = :mine
  end
  class ArrayKid < Array
    def a = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
    def a = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
  end
end
p Own::NearKid.new.n, Own::ArrayKid.new.a
