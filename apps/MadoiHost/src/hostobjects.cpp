// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "hostobjects.h"

#include <cstring>

namespace MadoiHost {

namespace {
inline bool eq (const TUID a, const FUID& b) { return FUnknownPrivate::iidEqual (a, b.toTUID ()); }

template <class I, class T>
tresult answer (T* self, const TUID _iid, void** obj)
{
	if (eq (_iid, FUnknown::iid) || eq (_iid, I::iid))
	{
		self->addRef ();
		*obj = static_cast<I*> (self);
		return kResultOk;
	}
	*obj = nullptr;
	return kNoInterface;
}
} // namespace

//------------------------------------------------------------------------
tresult PLUGIN_API AttributeList::setInt (AttrID id, int64 value)
{
	if (!id) return kInvalidArgument;
	ints_[id] = value;
	return kResultTrue;
}
tresult PLUGIN_API AttributeList::getInt (AttrID id, int64& value)
{
	auto it = id ? ints_.find (id) : ints_.end ();
	if (it == ints_.end ()) return kResultFalse;
	value = it->second;
	return kResultTrue;
}
tresult PLUGIN_API AttributeList::setFloat (AttrID id, double value)
{
	if (!id) return kInvalidArgument;
	floats_[id] = value;
	return kResultTrue;
}
tresult PLUGIN_API AttributeList::getFloat (AttrID id, double& value)
{
	auto it = id ? floats_.find (id) : floats_.end ();
	if (it == floats_.end ()) return kResultFalse;
	value = it->second;
	return kResultTrue;
}
tresult PLUGIN_API AttributeList::setString (AttrID id, const TChar* string)
{
	if (!id || !string) return kInvalidArgument;
	strings_[id] = std::u16string (reinterpret_cast<const char16_t*> (string));
	return kResultTrue;
}
tresult PLUGIN_API AttributeList::getString (AttrID id, TChar* string, uint32 sizeInBytes)
{
	auto it = id ? strings_.find (id) : strings_.end ();
	if (it == strings_.end () || !string || sizeInBytes < sizeof (TChar)) return kResultFalse;
	size_t n = std::min<size_t> (it->second.size (), sizeInBytes / sizeof (TChar) - 1);
	memcpy (string, it->second.data (), n * sizeof (TChar));
	string[n] = 0;
	return kResultTrue;
}
tresult PLUGIN_API AttributeList::setBinary (AttrID id, const void* data, uint32 sizeInBytes)
{
	if (!id) return kInvalidArgument;
	auto& v = binaries_[id];
	v.assign (static_cast<const char*> (data), static_cast<const char*> (data) + (data ? sizeInBytes : 0));
	return kResultTrue;
}
tresult PLUGIN_API AttributeList::getBinary (AttrID id, const void*& data, uint32& sizeInBytes)
{
	auto it = id ? binaries_.find (id) : binaries_.end ();
	if (it == binaries_.end ()) return kResultFalse;
	data = it->second.data ();
	sizeInBytes = static_cast<uint32> (it->second.size ());
	return kResultTrue;
}
tresult PLUGIN_API AttributeList::queryInterface (const TUID _iid, void** obj)
{
	return answer<IAttributeList> (this, _iid, obj);
}

//------------------------------------------------------------------------
Message::Message () : attrs_ (new AttributeList) {}
Message::~Message () { attrs_->release (); }
tresult PLUGIN_API Message::queryInterface (const TUID _iid, void** obj)
{
	return answer<IMessage> (this, _iid, obj);
}

//------------------------------------------------------------------------
tresult PLUGIN_API HostApplication::getName (String128 name)
{
	const char16_t* s = u"MadoiHost";
	int i = 0;
	for (; s[i] && i < 127; ++i) name[i] = s[i];
	name[i] = 0;
	return kResultOk;
}
tresult PLUGIN_API HostApplication::createInstance (TUID cid, TUID _iid, void** obj)
{
	if (eq (cid, IMessage::iid) && eq (_iid, IMessage::iid))
	{
		*obj = static_cast<IMessage*> (new Message);
		return kResultOk;
	}
	if (eq (cid, IAttributeList::iid) && eq (_iid, IAttributeList::iid))
	{
		*obj = static_cast<IAttributeList*> (new AttributeList);
		return kResultOk;
	}
	*obj = nullptr;
	return kResultFalse;
}
tresult PLUGIN_API HostApplication::queryInterface (const TUID _iid, void** obj)
{
	return answer<IHostApplication> (this, _iid, obj);
}

//------------------------------------------------------------------------
tresult PLUGIN_API MemoryStream::read (void* buffer, int32 numBytes, int32* numBytesRead)
{
	int64 avail = static_cast<int64> (data_.size ()) - pos_;
	int32 n = static_cast<int32> (std::max<int64> (0, std::min<int64> (numBytes, avail)));
	if (n > 0) memcpy (buffer, data_.data () + pos_, n);
	pos_ += n;
	if (numBytesRead) *numBytesRead = n;
	return kResultOk;
}
tresult PLUGIN_API MemoryStream::write (void* buffer, int32 numBytes, int32* numBytesWritten)
{
	if (numBytes < 0) return kInvalidArgument;
	if (pos_ + numBytes > static_cast<int64> (data_.size ())) data_.resize (static_cast<size_t> (pos_ + numBytes));
	if (numBytes > 0) memcpy (data_.data () + pos_, buffer, numBytes);
	pos_ += numBytes;
	if (numBytesWritten) *numBytesWritten = numBytes;
	return kResultOk;
}
tresult PLUGIN_API MemoryStream::seek (int64 pos, int32 mode, int64* result)
{
	int64 base = mode == kIBSeekCur ? pos_ : mode == kIBSeekEnd ? static_cast<int64> (data_.size ()) : 0;
	int64 p = base + pos;
	if (p < 0) return kInvalidArgument;
	pos_ = p;
	if (result) *result = pos_;
	return kResultOk;
}
tresult PLUGIN_API MemoryStream::tell (int64* pos)
{
	if (pos) *pos = pos_;
	return kResultOk;
}
tresult PLUGIN_API MemoryStream::queryInterface (const TUID _iid, void** obj)
{
	return answer<IBStream> (this, _iid, obj);
}

//------------------------------------------------------------------------
tresult PLUGIN_API ParamQueue::getPoint (int32 index, int32& sampleOffset, ParamValue& value)
{
	if (index < 0 || index >= count_) return kResultFalse;
	sampleOffset = offsets_[index];
	value = values_[index];
	return kResultOk;
}
tresult PLUGIN_API ParamQueue::addPoint (int32 sampleOffset, ParamValue value, int32& index)
{
	// 同じ位置なら上書き(ブロック先頭にまとめて置くので、普通は 1 点だけになる)
	for (int32 i = 0; i < count_; ++i)
		if (offsets_[i] == sampleOffset)
		{
			values_[i] = value;
			index = i;
			return kResultOk;
		}
	if (count_ >= kMaxPoints) return kResultFalse;
	offsets_[count_] = sampleOffset;
	values_[count_] = value;
	index = count_++;
	return kResultOk;
}
tresult PLUGIN_API ParamQueue::queryInterface (const TUID _iid, void** obj)
{
	return answer<IParamValueQueue> (this, _iid, obj);
}

IParamValueQueue* PLUGIN_API ParamChanges::getParameterData (int32 index)
{
	return index >= 0 && index < count_ ? &queues_[index] : nullptr;
}
IParamValueQueue* PLUGIN_API ParamChanges::addParameterData (const ParamID& id, int32& index)
{
	for (int32 i = 0; i < count_; ++i)
		if (queues_[i].getParameterId () == id)
		{
			index = i;
			return &queues_[i];
		}
	if (count_ >= kMaxParams) return nullptr;
	queues_[count_].reset (id);
	index = count_;
	return &queues_[count_++];
}
tresult PLUGIN_API ParamChanges::queryInterface (const TUID _iid, void** obj)
{
	return answer<IParameterChanges> (this, _iid, obj);
}

//------------------------------------------------------------------------
void ParamTransfer::push (ParamID id, ParamValue value)
{
	uint32 w = write_.load (std::memory_order_relaxed);
	if (w - read_.load (std::memory_order_acquire) >= kSize) return; // 満杯(ふつうは起きない)
	items_[w % kSize] = {id, value};
	write_.store (w + 1, std::memory_order_release);
}
void ParamTransfer::drainTo (ParamChanges& changes)
{
	uint32 r = read_.load (std::memory_order_relaxed);
	uint32 w = write_.load (std::memory_order_acquire);
	for (; r != w; ++r)
	{
		const Item& it = items_[r % kSize];
		int32 qi = 0, pi = 0;
		if (auto* q = changes.addParameterData (it.id, qi)) q->addPoint (0, it.value, pi);
	}
	read_.store (r, std::memory_order_release);
}

//------------------------------------------------------------------------
tresult PLUGIN_API HostFrame::performEdit (ParamID id, ParamValue valueNormalized)
{
	if (transfer) transfer->push (id, valueNormalized);
	dirty = true;
	return kResultOk;
}
tresult PLUGIN_API HostFrame::restartComponent (int32 flags)
{
	if (onRestart) onRestart (flags);
	return kResultOk;
}
tresult PLUGIN_API HostFrame::resizeView (IPlugView* view, ViewRect* newSize)
{
	if (!view || !newSize) return kInvalidArgument;
	return onResize && onResize (view, newSize) ? kResultTrue : kResultFalse;
}
tresult PLUGIN_API HostFrame::queryInterface (const TUID _iid, void** obj)
{
	if (eq (_iid, FUnknown::iid) || eq (_iid, IComponentHandler::iid))
	{
		*obj = static_cast<IComponentHandler*> (this);
		return kResultOk;
	}
	if (eq (_iid, IPlugFrame::iid))
	{
		*obj = static_cast<IPlugFrame*> (this);
		return kResultOk;
	}
	*obj = nullptr;
	return kNoInterface;
}

} // namespace MadoiHost
