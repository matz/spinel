class CondReqInst
  def loaded_m = 11
  def self.loaded_cm = 21
  attr_reader :loaded_x
  attr_accessor :loaded_y
  define_method(:loaded_dm) { 31 }
end

module CondReqMod
  def mod_loaded = :mod_loaded
end

class Array
  def cond_req_loaded_ext = size + 2
end

class CondReqPt
  def total_loaded = x + y
end

class CondReqData
  def total_loaded = x + y
end

def cond_req_loaded_top = 41
