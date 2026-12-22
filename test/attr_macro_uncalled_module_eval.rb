# A module_eval of a String in a method nothing calls (net/protocol's
# Protocol.protocol_param) writes no constant: a constant a class macro
# reads stays the value its one assignment gave it, so the macro's guard
# is decided and the accessor it declares is known.

module Protocol
  def self.protocol_param(name, val)
    module_eval(<<-End, __FILE__, __LINE__ + 1)
      def #{name}
        #{val}
      end
    End
  end
end

module Params
  RESERVED = %w[id type].freeze

  def param(name, reserved: false)
    attr_accessor(name) unless reserved || RESERVED.include?(name.to_s)
  end
end

class Job
  extend Params

  param :path
  param :id
  param :secret, reserved: true
end

job = Job.new
job.path = "/tmp"
puts job.path
p job.respond_to?(:path=)
p job.respond_to?(:id)
p job.respond_to?(:secret)
p Protocol.respond_to?(:other)
