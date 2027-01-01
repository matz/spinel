module HTTP2
  class Stream
    include Emitter
    DEFAULT_WEIGHT = 16
    def initialize(connection:, id:, weight: DEFAULT_WEIGHT, dependency: 0, exclusive: false, parent: nil, state: :idle)
      @listeners = Hash.new { |hash, key| hash[key] = [] }
    end
    def receive(frame)
      case frame_type
      when :data
        if trailer_block ||
          verify_trailers(frame)
        end
      end
    end
    def headers(headers, end_headers: true, end_stream: false)
      flags = end_headers ? END_HEADERS : 0
      send_frame(type: :headers, flags: flags, payload: headers)
    end
    def push_promise(parent, headers, flags)
      send_frame(
      )
    end
    def send_frame(frame)
      manage_state(frame) do
        emit(:frame, frame)
      end
    end
    def transition(frame, sending)
      case @state
      when :idle
        if sending
          case frame[:type]
          when :headers
          end
        end
        if sending
          case frame[:type]
          when :priority
          end
        end
      end
    end
    def event(newstate)
      case newstate
      when :open
      end
    end
    def manage_state(frame)
      yield
    end
  end
end
