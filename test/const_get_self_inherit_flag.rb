# const_get with a false inherit flag on self, in a class method or a class
# body, reads the own constant of the class the call runs on.
class Base
  LIMIT = 1
  class Part; end

  def self.own = const_get(:LIMIT, false)
  def self.own_self = self.const_get("LIMIT", nil)
  def self.any = const_get(:LIMIT, true)
  def self.pick(flag) = const_get(:LIMIT, flag)
  def self.staged = const_get(:LIMIT, order)
  def self.order = (puts "flag"; false)
  def self.named(name) = const_get(name, false)
  def self.part = const_get(:Part, false)
  def self.text = const_get(:String, false)
  def self.each_name = [:LIMIT, :EXTRA].map { |n| const_defined?(n, false) ? const_get(n, false) : nil }

  class << self
    def meta = const_get(:LIMIT, false)
  end
end

class Plain < Base
  EXTRA = 2
  p const_get(:EXTRA, false)
  begin
    const_get(:LIMIT, false)
  rescue NameError => e
    p e.message, e.name, e.receiver
  end
end

class Own < Base
  LIMIT = 3
  class Part; end
end

module Mod
  SIZE = 4
  def self.own(name) = const_get(name, false)
end

def try
  p yield
rescue NameError => e
  p [e.class, e.message, e.name, e.receiver]
end

[Base, Plain, Own].each do |k|
  try { k.own }
  try { k.own_self }
  try { k.any }
  try { k.pick(false) }
  try { k.pick(nil) }
  try { k.pick(true) }
  try { k.staged }
  try { k.named(:LIMIT) }
  try { k.named("LIMIT") }
  try { k.named(:EXTRA) }
  try { k.part }
  try { k.text }
  try { k.each_name }
  try { k.meta }
end
try { Mod.own(:SIZE) }
try { Mod.own(:String) }
