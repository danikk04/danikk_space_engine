#include <danikk_space_engine/gui/registry/registry.h>
#include <danikk_space_engine/gui/registry/registry_impl.h>

namespace danikk_space_engine
{
	/** @copydoc GUIRegistry::addMessage */
	void GUIRegistry::addMessage(const String& text)
	{
		if(text.empty()) return;

		data->message_log.messages.pushCtor();
		for(size_t index = data->message_log.messages.size() - 1; index > 0; --index)
			data->message_log.messages[index] = static_cast<gui_detail::MessageLog::Message&&>(
				data->message_log.messages[index - 1]);
		data->message_log.messages[0].text = text;
		data->message_log.messages[0].remaining_seconds = 10.0f;
	}

	/** @copydoc GUIRegistry::updateMessages */
	void GUIRegistry::updateMessages(float dt)
	{
		for(size_t index = 0; index < data->message_log.messages.size();)
		{
			gui_detail::MessageLog::Message& message = data->message_log.messages[index];
			message.remaining_seconds -= dt;
			if(message.remaining_seconds > 0.0f)
			{
				++index;
				continue;
			}

			for(size_t shift = index + 1; shift < data->message_log.messages.size(); ++shift)
				data->message_log.messages[shift - 1] =
					static_cast<gui_detail::MessageLog::Message&&>(data->message_log.messages[shift]);
			data->message_log.messages.resize(data->message_log.messages.size() - 1);
		}

		String text;
		for(const gui_detail::MessageLog::Message& message : data->message_log.messages)
		{
			text << message.text << '\n';
		}
		getGUISystem().getText(data->message_log.label).text = static_cast<String&&>(text);
		getGUISystem().getElement(data->message_log.label).flags.set(GUIElementFlags::visible, data->message_log.messages.size() > 0);
	}
}
