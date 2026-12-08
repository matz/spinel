# A to_json whose super is json's Object#to_json, in a program that makes
# no JSON::State: generate's ascii_only and script_safe are in force there.
require "json"
class A
  def to_s = "é"
  def to_json(*a) = super
end
class P
  def to_s = "é"
  def to_json(st = nil) = super
end
class Q
  def to_s = "é/"
  def to_json(st = nil) = super(st)
end
class Z
  def to_s = "é"
  def to_json(*) = super()
end
puts JSON.generate([A.new, P.new, Q.new, Z.new], ascii_only: true)
puts JSON.generate([A.new, P.new, Q.new, Z.new], script_safe: true)
puts JSON.generate([A.new, P.new, Q.new, Z.new])
puts A.new.to_json(ascii_only: true), P.new.to_json, Q.new.to_json({ ascii_only: true }), A.new.to_json(5)
puts JSON.pretty_generate({ "k" => A.new })
puts JSON.dump([A.new])
