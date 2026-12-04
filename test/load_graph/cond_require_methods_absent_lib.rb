class CondReqInst
  def absent_m = 10
  def self.absent_cm = 20
  attr_reader :absent_x
  attr_accessor :absent_y
  define_method(:absent_dm) { 30 }
end

class CondReqOther
  def shared_m = :absent
end

module CondReqMod
  def mod_absent = :mod_absent
end

class Array
  def cond_req_absent_ext = size + 1
end

class CondReqPt
  def total_absent = x + y
end

class CondReqData
  def total_absent = x + y
end

def cond_req_absent_top = 40

require_relative "cond_require_methods_nested_lib"
