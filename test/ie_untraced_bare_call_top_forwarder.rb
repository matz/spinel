# A top-level def that only hands its block on to a class method of the same
# name (as a spec library's `describe` does), called bare in a block that an
# instance_exec runs where no trace reaches its literal: on a self that is no
# Class value the call is the top-level def's, nested or not.
module Spec
  def self.describe(name, &body)
    puts "group #{name}"
    body.call
  end
end

def describe(name, &body) = Spec.describe(name, &body)

describe("outer") { describe("inner") { puts "body" } }

class Group
  def label = "a group"
end

KEPT = []
def keep(&b) = KEPT << b
keep { describe("kept") { describe("deeper") { puts "kept body" } } }
keep do
  puts label
  describe("after a label") { puts "last" }
end
KEPT.each { |b| Group.new.instance_exec(&b) }
