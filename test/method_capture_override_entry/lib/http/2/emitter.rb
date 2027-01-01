module HTTP2
  module Emitter
    def on(event, &block)
      @listeners[event] << block
    end
    def once(event, &block)
    end
    def emit(event, *args, &block)
      @listeners[event].delete_if do |cb|
        :delete == cb.call(*args, &block) # rubocop:disable Style/YodaCondition
      end
    end
  end
end
