# frozen_string_literal: true
require "tempfile"
require "delegate"

tf1 = Tempfile.new("eq_a")
tf2 = Tempfile.new("eq_b")
f1 = tf1.to_io
sd = SimpleDelegator.new(f1)

p [:eq, tf1 == tf1, tf1 == f1, f1 == tf1, tf1 == tf2, tf1 == sd, sd == tf1]
p [:neq, tf1 != tf1, tf1 != f1, f1 != tf1, tf1 != tf2]
p [:eql, tf1.eql?(tf1), tf1.eql?(f1), f1.eql?(tf1), tf1.eql?(tf2), tf1.eql?(sd), sd.eql?(tf1)]
p [:equal, tf1.equal?(tf1), tf1.equal?(f1)]
p [:hash_eq, tf1.hash == f1.hash]
p [:hash_lookup, { f1 => :file }[tf1], { tf1 => :tf }[f1], { tf1 => :tf }[tf1]]

tf1.close
r = tf1.open
p [:open, tf1 == r, tf1 != r, tf1.eql?(r), tf1.hash == r.hash, tf1 == f1, tf1.eql?(f1)]

tf1.close!
p [:closed, tf1 == tf1, tf1 == r, tf1.eql?(r)]
tf2.close!
