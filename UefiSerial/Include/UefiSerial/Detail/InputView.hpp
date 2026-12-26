#pragma once

#include <UefiSerial/Error.hpp>

#include <array>
#include <cstddef>
#include <iterator>
#include <optional>
#include <ranges>
#include <utility>

namespace UefiSerial::Detail
{
	template <class T, std::size_t Capacity, class Reader>
	class InputView final :
		public std::ranges::view_interface<InputView<T, Capacity, Reader>>
	{
		static_assert(
			Capacity > 0
		);

		Reader Reader_;
		std::array<char, Capacity> Buffer_;
		std::optional<ReadResult<T>> Current_;

		auto Current() -> const ReadResult<T>&
		{
			if (!Current_)
			{
				Current_.emplace(
					Reader_.Read(Buffer_)
				);
			}

			return *Current_;
		}

		class Iterator
		{
		public:
			using iterator_concept = std::input_iterator_tag;
			using value_type = ReadResult<T>;
			using difference_type = std::ptrdiff_t;

			explicit Iterator(
				InputView& View
			) noexcept :
				View_{ &View }
			{
			}

			Iterator(
				Iterator&&
			) noexcept = default;

			auto operator=(
				Iterator&&
			) noexcept -> Iterator& = default;

			auto operator*() const -> const value_type&
			{
				return View_->Current();
			}

			auto operator++() -> Iterator&
			{
				const auto& Item = **this;
				const bool Stop = !Item && !Item.error().CanContinueLineRange();

				View_->Current_.reset();

				if (Stop)
				{
					View_ = nullptr;
				}

				return *this;
			}

			auto operator++(int) -> void
			{
				++*this;
			}

			auto operator==(
				std::default_sentinel_t
			) const noexcept -> bool
			{
				return View_ == nullptr;
			}

		private:
			InputView* View_;
		};

	public:
		explicit InputView(
			Reader Source
		) noexcept :
			Reader_{ std::move(Source) }
		{
		}

		// A cached record may refer to the original view's buffer.
		InputView(
			const InputView& Other
		) noexcept :
			Reader_{ Other.Reader_ }
		{
		}

		auto operator=(
			const InputView& Other
		) noexcept -> InputView&
		{
			if (this != &Other)
			{
				Current_.reset();
				Reader_ = Other.Reader_;
			}

			return *this;
		}

		auto begin() & noexcept -> Iterator
		{
			return Iterator
			{
				*this
			};
		}

		auto end() const noexcept -> std::default_sentinel_t
		{
			return {};
		}
	};
}
