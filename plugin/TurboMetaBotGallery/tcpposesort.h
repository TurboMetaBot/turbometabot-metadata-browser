#pragma once

#include <QString>

/** Gallery sort column (CMS SQL ORDER BY). Filename is default. */
enum class TcpPoseGallerySortMode : int {
	Filename = 0,
	ProductName,
	Artist,
	DateInstalled,
	DatePurchased,
	DateAdded,
	LastUpdated
};

inline TcpPoseGallerySortMode tcpPoseGallerySortModeFromInt( int value )
{
	switch( value ){
	case static_cast<int>( TcpPoseGallerySortMode::ProductName ):
		return TcpPoseGallerySortMode::ProductName;
	case static_cast<int>( TcpPoseGallerySortMode::Artist ):
		return TcpPoseGallerySortMode::Artist;
	case static_cast<int>( TcpPoseGallerySortMode::DateInstalled ):
		return TcpPoseGallerySortMode::DateInstalled;
	case static_cast<int>( TcpPoseGallerySortMode::DatePurchased ):
		return TcpPoseGallerySortMode::DatePurchased;
	case static_cast<int>( TcpPoseGallerySortMode::DateAdded ):
		return TcpPoseGallerySortMode::DateAdded;
	case static_cast<int>( TcpPoseGallerySortMode::LastUpdated ):
		return TcpPoseGallerySortMode::LastUpdated;
	default:
		return TcpPoseGallerySortMode::Filename;
	}
}

inline QString tcpPoseGallerySortModeLogLabel( TcpPoseGallerySortMode mode )
{
	switch( mode ){
	case TcpPoseGallerySortMode::ProductName:
		return QStringLiteral( "product_name" );
	case TcpPoseGallerySortMode::Artist:
		return QStringLiteral( "artist" );
	case TcpPoseGallerySortMode::DateInstalled:
		return QStringLiteral( "date_installed" );
	case TcpPoseGallerySortMode::DatePurchased:
		return QStringLiteral( "date_purchased" );
	case TcpPoseGallerySortMode::DateAdded:
		return QStringLiteral( "date_added" );
	case TcpPoseGallerySortMode::LastUpdated:
		return QStringLiteral( "last_updated" );
	default:
		return QStringLiteral( "filename" );
	}
}
