class V
  module Reqs
    def self.included(base)
      base.extend(ClassMethods)
    end

    module ClassMethods
      def req(**options) = reqs.merge!(options)
      def reqs = @reqs ||= {}
      def inherited(sub)
        super
        each_req([self], :reqs) { |v, n, x| sub.req(n => x) }
      end

      def each_req(list, reader)
        list.each { |v| v.public_send(reader).each { |n, x| yield v, n, x } }
      end
    end
  end
end
