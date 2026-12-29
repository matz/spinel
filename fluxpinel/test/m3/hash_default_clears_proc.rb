# frozen_string_literal: true

h = Hash.new { |_h, k| [:proc, k] }
p [h[:a], h.default, h.default_proc.nil?]

h.default = 42
p [h[:a], h.default, h.default_proc]

h.default_proc = proc { |_h, k| [:proc2, k] }
p [h[:b], h.default, h.default_proc.nil?]

h.default = nil
p [h[:b], h.default, h.default_proc]

class SubHash < Hash; end
s = SubHash.new
s.default_proc = proc { :sub }
s.default = :val
p [s[:k], s.default, s.default_proc]

f = Hash.new { :frozen_proc }.freeze
begin
  f.default = 1
rescue FrozenError
  p :frozen_error
end
p [f[:k], f.default_proc.nil?]
