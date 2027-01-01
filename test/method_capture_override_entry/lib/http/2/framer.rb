module HTTP2
  END_HEADERS = 0b0100 # 4
  class Framer
    DEFAULT_MAX_FRAME_SIZE = 2 << 13
    MAX_STREAM_ID = 0x7fffffff
    FRAME_TYPES = {
    }.freeze
    def initialize(local_max_frame_size = DEFAULT_MAX_FRAME_SIZE,
                   remote_max_frame_size = DEFAULT_MAX_FRAME_SIZE)
    end
    def generate(frame)
      case frame[:type]
      when :headers
        settings = frame[:payload]
        case settings
        when String
          length = settings.bytesize
        else
          settings.each do |(k, v)|
          end
        end
      end
    end
    def parse(buf)
      if FRAME_TYPES_WITH_PADDING.include?(type)
      end
    end
  end
end
